// PlaytestBridge: localhost HTTP/JSON automation and visual testing bridge for Ragexe.
// Stays dormant (installs no hooks, opens no socket) unless Enabled=true or YUFA_PLAYTEST_PORT is set.
//
// Hooks when active:
// - CMode::TakeScreenshot: runs once per frame right after g_renderer->Present(1) in both CLoginMode and CGameMode.
//   Starts the localhost HTTP worker lazily on the first frame (never in RoPlugin_Init), ticks the auto-login state
//   machine, drains queued HTTP requests safely on the game thread, and captures live backbuffer PNG screenshots.
// - CMouse::Update: injects frame-stepped synthetic mouse moves, clicks, right-clicks, double-clicks, drags, and wheel
//   events directly into g_mouse without moving the OS cursor or requiring window focus.
// - UIWindowMgr::SendNotice: records chat and system messages (UIM_PUSHINTOCHATHISTORY / UIM_PUSHINTOCHATHISTORY2) into
//   a ring buffer exposed through GET /state.
// - boss::ReceiveTelegraph / ReceiveMark / ReceiveCast / ReceiveUpdate / Clear: mirrors active Yufa boss mechanics so
//   automated audits can inspect telegraphs, marks, tethers, cast bars, banners, and enrage timers in JSON.
#include <d3d9.h>

#include "RoPlugin.h"
#include "BridgeCommon.h"
#include "BridgeServer.h"

#include "Client/Application/ApplicationWindow.h"
#include "Client/Input/Mouse.h"
#include "Client/Mode/CGameMode.h"
#include "Client/Mode/CLoginMode.h"
#include "Client/Mode/CMode.h"
#include "Client/Mode/ModeMessage.h"
#include "Client/Mode/ModeMgr.h"
#include "Client/Session/Session.h"
#include "Contents/Actors/GameActor.h"
#include "Contents/Actors/Item.h"
#include "Contents/Actors/Pc.h"
#include "Contents/Camera/Camera.h"
#include "Contents/Items/ItemInfo.h"
#include "Contents/Skills/SkillInfo.h"
#include "Contents/World/World.h"
#include "Render/DX7/RendererDX7.h"
#include "Render/DX9/DeviceOwnerDX9.h"
#include "Render/DX9/RendererDX9.h"
#include "Render/Renderer.h"
#include "Resource/World/TerrainResource.h"
#include "UI/Dialogs/UIChooseWnd.h"
#include "UI/Dialogs/UIMessageBox.h"
#include "UI/Dialogs/UINpcEditDialogWnd.h"
#include "UI/Dialogs/UISayDialogWnd.h"
#include "UI/Lists/UIListBox.h"
#include "UI/Login/UINewSelectCharWnd.h"
#include "UI/Text/UITagTextViewer.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIWindow.h"
#include "UI/Window/UIWindowMgr.h"
#include "UI/Window/WindowId.h"
#include "Yufa/Boss/BossMechanics.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <gdiplus.h>
#include <jsoncons/json.hpp>
#include <objbase.h>
#include <objidl.h>
#include <string>
#include <vector>

namespace {
  using jsoncons::json;
  using namespace playtest;

  const RoHostApi* g_host = nullptr;
  int g_configuredPort = 19500;
  bool g_initializedRuntime = false;
  std::uint64_t g_frameCount = 0;
  ULONG_PTR g_gdiplusToken = 0;
  bool g_gdiplusReady = false;
  CLSID g_pngClsid{};
  bool g_pngClsidReady = false;
  std::uint32_t g_shotSeq = 0;
  IDirect3DDevice9* g_dx9Device = nullptr;
  bool g_inPrePresent = false;
  std::string g_offscreenPng;
  UINT g_offscreenWidth = 0;
  UINT g_offscreenHeight = 0;

  // Original hook targets.
  void (CMode::*g_origTakeScreenshot)() = nullptr;
  bool (CRendererDX9::*g_origDrawDX9)() = nullptr;
  void (CRendererDX9::*g_origPresentDX9)(bool) = nullptr;
  void (CRendererDX7::*g_origPresentDX7)(bool) = nullptr;
  void (CMouse::*g_origMouseUpdate)() = nullptr;
  int (UIWindowMgr::*g_origSendNotice)(int, std::intptr_t, std::intptr_t, std::intptr_t, std::intptr_t, std::intptr_t) = nullptr;
  void (*g_origBossTelegraph)(const void*, unsigned) = nullptr;
  void (*g_origBossMark)(const void*, unsigned) = nullptr;
  void (*g_origBossCast)(const void*, unsigned) = nullptr;
  void (*g_origBossUpdate)(const void*, unsigned) = nullptr;
  void (*g_origBossClear)() = nullptr;

  // ---- Chat ring buffer ----
  struct ChatLine {
    std::uint64_t seq = 0;
    std::uint32_t tick = 0;
    std::uint32_t color = 0xFFFFFF;
    std::string text;
  };
  constexpr std::size_t kMaxChatLines = 256;
  std::deque<ChatLine> g_chatLog;
  std::uint64_t g_chatSeq = 0;

  // ---- Synthetic mouse step queue ----
  struct MouseStep {
    int x = 0;
    int y = 0;
    std::uint8_t left = 0;
    std::uint8_t right = 0;
    int wheel = 0;
    int framesLeft = 1;
  };
  std::deque<MouseStep> g_mouseSteps;

  // ---- Auto-login state machine ----
  struct AutoLoginState {
    bool active = false;
    bool credentialsSent = false;
    bool charSelected = false;
    int accountIndex = 0;
    int serverIndex = 0;
    int charSlot = 0;
    std::string username;
    std::string password;
    std::string charName;
    std::uint32_t lastStepTick = 0;
    std::string lastStatus;
  };
  AutoLoginState g_autoLogin;

  void ClearAutoLogin(const char* status) {
    if (!g_autoLogin.password.empty()) {
      SecureZeroMemory(g_autoLogin.password.data(), g_autoLogin.password.size());
    }
    g_autoLogin.password.clear();
    g_autoLogin.username.clear();
    g_autoLogin.charName.clear();
    g_autoLogin.active = false;
    g_autoLogin.credentialsSent = false;
    g_autoLogin.charSelected = false;
    g_autoLogin.lastStatus = status ? status : "";
  }

  // ---- Active Yufa Boss Mechanics mirror ----
#pragma pack(push, 1)
  struct BossTelegraphWire {
    std::uint16_t packetType;
    std::uint16_t packetLength;
    std::uint32_t id;
    std::uint32_t sourceAid;
    std::uint32_t followAid;
    std::int16_t x;
    std::int16_t y;
    std::uint32_t total;
    std::uint32_t remaining;
    std::uint32_t linger;
    std::uint8_t kind;
    std::uint8_t color;
    std::uint8_t flags;
    std::uint8_t need;
    std::uint16_t telegraphEffect;
    std::uint16_t impactEffect;
    std::int16_t left;
    std::int16_t bottom;
    std::uint16_t width;
    std::uint16_t height;
  };

  struct BossMarkWire {
    std::uint16_t packetType;
    std::uint32_t id;
    std::uint32_t targetAid;
    std::uint32_t sourceAid;
    std::uint32_t duration;
    std::uint8_t type;
    std::uint8_t color;
    std::uint8_t param;
    std::uint8_t param2;
  };

  struct BossCastWire {
    std::uint16_t packetType;
    std::uint16_t packetLength;
    std::uint32_t id;
    std::uint32_t sourceAid;
    std::uint32_t total;
    std::uint32_t remaining;
    std::uint8_t type;
    std::uint8_t flags;
    std::uint8_t color;
    std::uint8_t progress;
  };

  struct BossUpdateWire {
    std::uint16_t packetType;
    std::uint32_t id;
    std::uint8_t op;
    std::uint8_t value;
  };
#pragma pack(pop)

  struct TrackedTelegraph {
    std::uint32_t id = 0;
    std::uint32_t sourceAid = 0;
    std::uint32_t followAid = 0;
    int x = 0;
    int y = 0;
    int left = 0;
    int bottom = 0;
    int width = 0;
    int height = 0;
    std::uint32_t total = 0;
    std::uint32_t remaining = 0;
    std::uint32_t linger = 0;
    std::uint32_t receivedTick = 0;
    int kind = 0;
    int color = 0;
    int flags = 0;
    int need = 0;
  };

  struct TrackedMark {
    std::uint32_t id = 0;
    std::uint32_t targetAid = 0;
    std::uint32_t sourceAid = 0;
    std::uint32_t duration = 0;
    std::uint32_t receivedTick = 0;
    int type = 0;
    int color = 0;
    int param = 0;
    int param2 = 0;
  };

  struct TrackedCast {
    std::uint32_t id = 0;
    std::uint32_t sourceAid = 0;
    std::uint32_t total = 0;
    std::uint32_t remaining = 0;
    std::uint32_t receivedTick = 0;
    int type = 0;
    int flags = 0;
    int color = 0;
    int progress = 0;
    std::string text;
  };

  std::vector<TrackedTelegraph> g_bossTelegraphs;
  std::vector<TrackedMark> g_bossMarks;
  std::vector<TrackedCast> g_bossCasts;

  void PruneExpiredBossEntries(std::uint32_t now) {
    g_bossTelegraphs.erase(
      std::remove_if(g_bossTelegraphs.begin(), g_bossTelegraphs.end(), [now](const TrackedTelegraph& t) {
        const std::uint32_t ttl = (t.flags & 0x01) ? t.linger : (t.remaining + t.linger);
        return now - t.receivedTick > ttl + 1500U;
      }),
      g_bossTelegraphs.end());
    g_bossMarks.erase(
      std::remove_if(g_bossMarks.begin(), g_bossMarks.end(), [now](const TrackedMark& m) {
        return m.duration > 0 && (now - m.receivedTick > m.duration + 1000U);
      }),
      g_bossMarks.end());
    g_bossCasts.erase(
      std::remove_if(g_bossCasts.begin(), g_bossCasts.end(), [now](const TrackedCast& c) {
        return now - c.receivedTick > c.remaining + 1000U;
      }),
      g_bossCasts.end());
  }

  void BossTelegraphDetour(const void* packet, unsigned size) {
    if (packet && size >= sizeof(BossTelegraphWire)) {
      const auto* p = static_cast<const BossTelegraphWire*>(packet);
      TrackedTelegraph t{};
      t.id = p->id;
      t.sourceAid = p->sourceAid;
      t.followAid = p->followAid;
      t.x = p->x;
      t.y = p->y;
      t.left = p->left;
      t.bottom = p->bottom;
      t.width = p->width;
      t.height = p->height;
      t.total = p->total;
      t.remaining = p->remaining;
      t.linger = p->linger;
      t.receivedTick = timeGetTime();
      t.kind = p->kind;
      t.color = p->color;
      t.flags = p->flags;
      t.need = p->need;
      auto it = std::find_if(g_bossTelegraphs.begin(), g_bossTelegraphs.end(), [id = t.id](const TrackedTelegraph& e) {
        return e.id == id;
      });
      if (it != g_bossTelegraphs.end()) {
        *it = t;
      } else {
        g_bossTelegraphs.push_back(t);
      }
    }
    g_origBossTelegraph(packet, size);
  }

  void BossMarkDetour(const void* packet, unsigned size) {
    if (packet && size >= sizeof(BossMarkWire)) {
      const auto* p = static_cast<const BossMarkWire*>(packet);
      TrackedMark m{};
      m.id = p->id;
      m.targetAid = p->targetAid;
      m.sourceAid = p->sourceAid;
      m.duration = p->duration;
      m.receivedTick = timeGetTime();
      m.type = p->type;
      m.color = p->color;
      m.param = p->param;
      m.param2 = p->param2;
      g_bossMarks.push_back(m);
    }
    g_origBossMark(packet, size);
  }

  void BossCastDetour(const void* packet, unsigned size) {
    if (packet && size >= sizeof(BossCastWire)) {
      const auto* p = static_cast<const BossCastWire*>(packet);
      TrackedCast c{};
      c.id = p->id;
      c.sourceAid = p->sourceAid;
      c.total = p->total;
      c.remaining = p->remaining;
      c.receivedTick = timeGetTime();
      c.type = p->type;
      c.flags = p->flags;
      c.color = p->color;
      c.progress = p->progress;
      if (size > sizeof(BossCastWire)) {
        const char* txt = reinterpret_cast<const char*>(packet) + sizeof(BossCastWire);
        c.text = Cp1252ToUtf8(txt, size - sizeof(BossCastWire));
      }
      auto it = std::find_if(g_bossCasts.begin(), g_bossCasts.end(), [id = c.id](const TrackedCast& e) {
        return e.id == id;
      });
      if (it != g_bossCasts.end()) {
        *it = c;
      } else {
        g_bossCasts.push_back(c);
      }
    }
    g_origBossCast(packet, size);
  }

  void BossUpdateDetour(const void* packet, unsigned size) {
    if (packet && size >= sizeof(BossUpdateWire)) {
      const auto* p = static_cast<const BossUpdateWire*>(packet);
      if (p->op == 3) {
        for (auto& c : g_bossCasts) {
          if (c.id == p->id) {
            c.progress = p->value;
          }
        }
      } else {
        g_bossTelegraphs.erase(
          std::remove_if(g_bossTelegraphs.begin(), g_bossTelegraphs.end(), [id = p->id, op = p->op](const TrackedTelegraph& t) {
            return t.id == id && (op != 2 || t.linger == 0);
          }),
          g_bossTelegraphs.end());
        g_bossMarks.erase(
          std::remove_if(g_bossMarks.begin(), g_bossMarks.end(), [id = p->id](const TrackedMark& m) { return m.id == id; }),
          g_bossMarks.end());
        g_bossCasts.erase(
          std::remove_if(g_bossCasts.begin(), g_bossCasts.end(), [id = p->id](const TrackedCast& c) { return c.id == id; }),
          g_bossCasts.end());
      }
    }
    g_origBossUpdate(packet, size);
  }

  void BossClearDetour() {
    g_bossTelegraphs.clear();
    g_bossMarks.clear();
    g_bossCasts.clear();
    g_origBossClear();
  }

  // ---- Helper utilities ----
  std::string QueryParam(const std::string& query, const char* key) {
    if (query.empty() || !key) {
      return {};
    }
    const std::size_t keyLen = std::strlen(key);
    std::size_t pos = 0;
    while (pos < query.size()) {
      std::size_t amp = query.find('&', pos);
      if (amp == std::string::npos) {
        amp = query.size();
      }
      const std::size_t eq = query.find('=', pos);
      if (eq != std::string::npos && eq < amp) {
        if (eq - pos == keyLen && std::memcmp(query.data() + pos, key, keyLen) == 0) {
          return query.substr(eq + 1, amp - eq - 1);
        }
      }
      pos = amp + 1;
    }
    return {};
  }

  bool WorldToCellCoords(const CWorld* world, float wx, float wz, int& outX, int& outY) {
    if (!world || !world->terrain) {
      outX = 0;
      outY = 0;
      return false;
    }
    const C3dAttr* terrain = world->terrain;
    const float cell = static_cast<float>(terrain->cellSize > 0 ? terrain->cellSize : 5);
    outX = static_cast<int>(std::floor(wx / cell + static_cast<float>(terrain->width) * 0.5f));
    outY = static_cast<int>(std::floor(wz / cell + static_cast<float>(terrain->height) * 0.5f));
    return true;
  }

  std::string ToLowerAscii(std::string s) {
    for (char& c : s) {
      c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    }
    return s;
  }

  // ---- GDI+ PNG encoder ----
  bool EnsureGdiplusPngClsid() {
    if (!g_gdiplusReady) {
      Gdiplus::GdiplusStartupInput input;
      if (Gdiplus::GdiplusStartup(&g_gdiplusToken, &input, nullptr) != Gdiplus::Ok) {
        return false;
      }
      g_gdiplusReady = true;
    }
    if (g_pngClsidReady) {
      return true;
    }
    UINT num = 0;
    UINT size = 0;
    Gdiplus::GetImageEncodersSize(&num, &size);
    if (size == 0) {
      return false;
    }
    std::vector<std::uint8_t> buf(size);
    auto* info = reinterpret_cast<Gdiplus::ImageCodecInfo*>(buf.data());
    if (Gdiplus::GetImageEncoders(num, size, info) != Gdiplus::Ok) {
      return false;
    }
    for (UINT i = 0; i < num; ++i) {
      if (info[i].MimeType && wcscmp(info[i].MimeType, L"image/png") == 0) {
        g_pngClsid = info[i].Clsid;
        g_pngClsidReady = true;
        return true;
      }
    }
    return false;
  }

  bool EncodeBitmapToPngBytes(Gdiplus::Bitmap& bmp, std::string& outPng) {
    if (!EnsureGdiplusPngClsid()) {
      return false;
    }
    IStream* stream = nullptr;
    if (FAILED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) || !stream) {
      return false;
    }
    const Gdiplus::Status st = bmp.Save(stream, &g_pngClsid, nullptr);
    bool ok = false;
    if (st == Gdiplus::Ok) {
      HGLOBAL hMem = nullptr;
      if (SUCCEEDED(GetHGlobalFromStream(stream, &hMem)) && hMem) {
        const SIZE_T sz = GlobalSize(hMem);
        void* ptr = GlobalLock(hMem);
        if (ptr && sz > 0) {
          outPng.assign(static_cast<const char*>(ptr), sz);
          ok = true;
        }
        if (ptr) {
          GlobalUnlock(hMem);
        }
      }
    }
    stream->Release();
    return ok;
  }

  bool CaptureWindowFallbackPng(std::string& outPng) {
    if (!hWnd || !IsWindow(hWnd) || !EnsureGdiplusPngClsid()) {
      return false;
    }
    RECT rc{};
    if (!GetClientRect(hWnd, &rc) || rc.right <= 0 || rc.bottom <= 0) {
      return false;
    }
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    HDC wndDc = GetDC(hWnd);
    if (!wndDc) {
      return false;
    }
    HDC memDc = CreateCompatibleDC(wndDc);
    HBITMAP hBmp = CreateCompatibleBitmap(wndDc, w, h);
    HGDIOBJ old = SelectObject(memDc, hBmp);
    bool captured = PrintWindow(hWnd, memDc, PW_CLIENTONLY | PW_RENDERFULLCONTENT) != FALSE;
    if (!captured) {
      captured = BitBlt(memDc, 0, 0, w, h, wndDc, 0, 0, SRCCOPY) != FALSE;
    }
    SelectObject(memDc, old);
    bool ok = false;
    if (captured) {
      Gdiplus::Bitmap bmp(hBmp, nullptr);
      ok = bmp.GetLastStatus() == Gdiplus::Ok && EncodeBitmapToPngBytes(bmp, outPng);
    }
    DeleteObject(hBmp);
    DeleteDC(memDc);
    ReleaseDC(hWnd, wndDc);
    return ok;
  }

  bool CaptureDx9SurfacePng(IDirect3DDevice9* dev, IDirect3DSurface9* surface, std::string& outPng) {
    if (!dev || !surface || !EnsureGdiplusPngClsid()) {
      return false;
    }
    D3DSURFACE_DESC desc{};
    if (FAILED(surface->GetDesc(&desc)) || desc.Width == 0 || desc.Height == 0) {
      return false;
    }
    IDirect3DSurface9* sys = nullptr;
    if (FAILED(dev->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, &sys, nullptr)) || !sys) {
      return false;
    }
    if (FAILED(dev->GetRenderTargetData(surface, sys))) {
      sys->Release();
      return false;
    }
    D3DLOCKED_RECT lr{};
    if (FAILED(sys->LockRect(&lr, nullptr, D3DLOCK_READONLY))) {
      sys->Release();
      return false;
    }
    bool ok = false;
    if (desc.Format == D3DFMT_X8R8G8B8 || desc.Format == D3DFMT_A8R8G8B8) {
      Gdiplus::Bitmap bmp(static_cast<INT>(desc.Width), static_cast<INT>(desc.Height), lr.Pitch, PixelFormat32bppRGB,
                          static_cast<BYTE*>(lr.pBits));
      ok = bmp.GetLastStatus() == Gdiplus::Ok && EncodeBitmapToPngBytes(bmp, outPng);
    } else if (desc.Format == D3DFMT_R5G6B5) {
      Gdiplus::Bitmap bmp(static_cast<INT>(desc.Width), static_cast<INT>(desc.Height), lr.Pitch, PixelFormat16bppRGB565,
                          static_cast<BYTE*>(lr.pBits));
      ok = bmp.GetLastStatus() == Gdiplus::Ok && EncodeBitmapToPngBytes(bmp, outPng);
    } else if (desc.Format == D3DFMT_X1R5G5B5 || desc.Format == D3DFMT_A1R5G5B5) {
      Gdiplus::Bitmap bmp(static_cast<INT>(desc.Width), static_cast<INT>(desc.Height), lr.Pitch, PixelFormat16bppRGB555,
                          static_cast<BYTE*>(lr.pBits));
      ok = bmp.GetLastStatus() == Gdiplus::Ok && EncodeBitmapToPngBytes(bmp, outPng);
    }
    sys->UnlockRect();
    sys->Release();
    return ok;
  }

  bool CaptureDx9Png(IDirect3DDevice9* dev, std::string& outPng) {
    if (!dev) {
      return false;
    }
    IDirect3DSurface9* surface = nullptr;
    if (FAILED(dev->GetRenderTarget(0, &surface)) || !surface) {
      if (FAILED(dev->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &surface)) || !surface) {
        return false;
      }
    }
    const bool ok = CaptureDx9SurfacePng(dev, surface, outPng);
    surface->Release();
    return ok;
  }

  bool CaptureScreenshot(bool asBmp, std::string& outBytes) {
    if (!asBmp && !g_offscreenPng.empty()) {
      outBytes = std::move(g_offscreenPng);
      g_offscreenPng.clear();
      ++g_shotSeq;
      return true;
    }
    if (!asBmp && g_dx9Device && CaptureDx9Png(g_dx9Device, outBytes)) {
      ++g_shotSeq;
      return true;
    }
    char tempDir[MAX_PATH]{};
    if (g_renderer && GetTempPathA(MAX_PATH, tempDir) > 0) {
      char bmpPath[MAX_PATH]{};
      std::snprintf(bmpPath, sizeof(bmpPath), "%syufa_playtest_%lu_%u.bmp", tempDir,
                    static_cast<unsigned long>(GetCurrentProcessId()), ++g_shotSeq);
      if (g_renderer->SaveBitmap(bmpPath, nullptr) != 0) {
        if (asBmp) {
          std::FILE* f = nullptr;
          if (fopen_s(&f, bmpPath, "rb") == 0 && f) {
            std::fseek(f, 0, SEEK_END);
            const long sz = std::ftell(f);
            std::fseek(f, 0, SEEK_SET);
            if (sz > 0) {
              outBytes.resize(static_cast<std::size_t>(sz));
              const std::size_t got = std::fread(outBytes.data(), 1, outBytes.size(), f);
              outBytes.resize(got);
            }
            std::fclose(f);
          }
          DeleteFileA(bmpPath);
          if (!outBytes.empty()) {
            return true;
          }
        } else if (EnsureGdiplusPngClsid()) {
          int wlen = MultiByteToWideChar(CP_ACP, 0, bmpPath, -1, nullptr, 0);
          std::wstring widePath(static_cast<std::size_t>(wlen), L'\0');
          MultiByteToWideChar(CP_ACP, 0, bmpPath, -1, widePath.data(), wlen);
          bool ok = false;
          {
            Gdiplus::Bitmap bmp(widePath.c_str());
            if (bmp.GetLastStatus() == Gdiplus::Ok) {
              ok = EncodeBitmapToPngBytes(bmp, outBytes);
            }
          }
          DeleteFileA(bmpPath);
          if (ok) {
            if (g_host) {
              g_host->Log("%s: screenshot via CRenderer::SaveBitmap (bytes=%u)", kName, static_cast<unsigned>(outBytes.size()));
            }
            return true;
          }
        } else {
          DeleteFileA(bmpPath);
        }
      }
    }
    const bool fallbackOk = !asBmp && CaptureWindowFallbackPng(outBytes);
    if (g_host) {
      g_host->Log("%s: screenshot via PrintWindow fallback (ok=%d, bytes=%u)", kName, fallbackOk ? 1 : 0,
                  static_cast<unsigned>(outBytes.size()));
    }
    return fallbackOk;
  }

  // ---- Auto-login tick ----
  void TickAutoLogin() {
    if (!g_autoLogin.active) {
      return;
    }
    if (g_modeMgr.GetGameMode() != nullptr) {
      ClearAutoLogin("entered_game");
      return;
    }
    CLoginMode* lm = g_modeMgr.GetLoginMode();
    if (!lm) {
      return;
    }
    // Pause auto-login if a modal error popup is showing so callers can inspect it.
    if (!g_windowMgr.messageBoxes.empty() || g_windowMgr.HasModalWindow()) {
      g_autoLogin.lastStatus = "message_box_open";
      return;
    }
    const std::uint32_t now = timeGetTime();
    if (now - g_autoLogin.lastStepTick < 250U) {
      return;
    }

    switch (lm->cursorType) {
      case LOGIN_STATE_WARNING:
      case LOGIN_STATE_LICENSE:
        lm->pendingCursorType = LOGIN_STATE_LOGIN;
        g_autoLogin.lastStepTick = now;
        g_autoLogin.lastStatus = "skipped_intro";
        break;
      case LOGIN_STATE_SELECT_ACCOUNT:
        lm->SendMsg(LMM_SELECTACCOUNT, g_autoLogin.accountIndex, 0, 0, 0);
        g_autoLogin.lastStepTick = now;
        g_autoLogin.lastStatus = "selected_account";
        break;
      case LOGIN_STATE_SELECT_SERVER: {
        if (lm->serverCount <= 0) {
          break;
        }
        const int idx = g_autoLogin.credentialsSent ? g_autoLogin.serverIndex : g_autoLogin.accountIndex;
        const int clamped = (idx >= 0 && idx < lm->serverCount) ? idx : 0;
        g_windowMgr.CloseWindow(WID_SELECTSERVERWND);
        lm->SendMsg(LMM_SELECTSVR, clamped, 0, 0, 0);
        g_autoLogin.lastStepTick = now;
        g_autoLogin.lastStatus = g_autoLogin.credentialsSent ? "selected_char_server" : "selected_service";
        break;
      }
      case LOGIN_STATE_LOGIN: {
        if (g_autoLogin.username.empty()) {
          break;
        }
        const std::string userCp = Utf8ToCp1252(g_autoLogin.username);
        const std::string passCp = Utf8ToCp1252(g_autoLogin.password);
        lm->SendMsg(LMM_ID, reinterpret_cast<int>(userCp.c_str()), 0, 0, 0);
        lm->SendMsg(LMM_PASSWORD, reinterpret_cast<int>(passCp.c_str()), 0, 0, 0);
        g_windowMgr.CloseWindow(WID_LOGINWND);
        lm->SendMsg(LMM_CONNECT_TO_ACSVR, 0, 0, 0, 0);
        g_autoLogin.credentialsSent = true;
        g_autoLogin.lastStepTick = now;
        g_autoLogin.lastStatus = "sent_credentials";
        break;
      }
      case LOGIN_STATE_SELECT_CHARACTER: {
        if (g_autoLogin.charSelected || lm->characterCount <= 0) {
          break;
        }
        int chosen = -1;
        if (!g_autoLogin.charName.empty()) {
          const std::string needle = ToLowerAscii(g_autoLogin.charName);
          for (int i = 0; i < lm->characterCount; ++i) {
            if (ToLowerAscii(SafeFixedCp1252ToUtf8(lm->characters[i].name, sizeof(lm->characters[i].name))) == needle) {
              chosen = i;
              break;
            }
          }
        }
        if (chosen < 0 && g_autoLogin.charSlot >= 0) {
          for (int i = 0; i < lm->characterCount; ++i) {
            if (lm->characters[i].slot == g_autoLogin.charSlot) {
              chosen = i;
              break;
            }
          }
        }
        if (chosen < 0) {
          chosen = 0;
        }
        const CharacterInfo& info = lm->characters[chosen];
        g_charInfo = info;
        g_session.SetPlayerNameKey(reinterpret_cast<const unsigned char*>(info.name));
        lm->SendMsg(LMM_SELECT_CHARACTER, 0, 0, 0, 0);
        g_windowMgr.CloseWindow(WID_NEWSELECTCHARWND);
        lm->SendMsg(MM_COMMAND, LMM_TRANSFERCHARACTER, 0, 0, 0);
        g_autoLogin.charSelected = true;
        g_autoLogin.lastStepTick = now;
        g_autoLogin.lastStatus = "selected_character";
        break;
      }
      default:
        break;
    }
  }

  // ---- JSON state builders ----
  json BuildStateJson(const std::string& query) {
    json root;
    root["ok"] = true;
    root["pid"] = static_cast<std::uint32_t>(GetCurrentProcessId());
    root["port"] = BoundPort();
    root["frame"] = g_frameCount;
    root["tick"] = static_cast<std::uint32_t>(timeGetTime());
    root["fps"] = g_renderer ? static_cast<double>(g_renderer->FPS()) : 0.0;
    root["ping_ms"] = g_session.m_averagePing;
    root["screen"] = json::object({{"width", g_windowMgr.screenWidth}, {"height", g_windowMgr.screenHeight}});
    root["hwnd"] = reinterpret_cast<std::uintptr_t>(hWnd);

    CGameMode* gm = g_modeMgr.GetGameMode();
    CLoginMode* lm = g_modeMgr.GetLoginMode();
    root["mode"] = gm ? "game" : (lm ? "login" : "unknown");
    root["auto_login"] = json::object({{"active", g_autoLogin.active}, {"status", g_autoLogin.lastStatus}});

    if (lm) {
      json login;
      login["state"] = lm->cursorType;
      login["state_name"] = LoginStateName(lm->cursorType);
      login["pending_state"] = lm->pendingCursorType;
      login["wait_open"] = g_windowMgr.LookupWindow(WID_WAITWND) != nullptr;
      login["login_response_received"] = lm->loginResponseReceived;
      json servers = json::array();
      for (int i = 0; i < lm->serverCount && i < 100; ++i) {
        json s;
        s["index"] = i;
        s["name"] = SafeFixedCp1252ToUtf8(lm->serverList[i].address.name, sizeof(lm->serverList[i].address.name));
        s["users"] = lm->serverList[i].address.userCount;
        s["port"] = lm->serverList[i].address.port;
        servers.push_back(std::move(s));
      }
      login["servers"] = std::move(servers);
      json chars = json::array();
      for (int i = 0; i < lm->characterCount && i < 68; ++i) {
        const CharacterInfo& c = lm->characters[i];
        json cj;
        cj["slot"] = static_cast<int>(c.slot);
        cj["gid"] = c.gid;
        cj["name"] = SafeFixedCp1252ToUtf8(c.name, sizeof(c.name));
        cj["job"] = static_cast<int>(c.job);
        cj["level"] = static_cast<int>(c.level);
        cj["job_level"] = c.jobLevel;
        cj["hp"] = c.hp;
        cj["max_hp"] = c.maxHp;
        cj["sp"] = c.sp;
        cj["max_sp"] = c.maxSp;
        cj["zeny"] = c.zeny;
        cj["map"] = SafeFixedCp1252ToUtf8(c.mapName, sizeof(c.mapName));
        chars.push_back(std::move(cj));
      }
      login["characters"] = std::move(chars);
      root["login"] = std::move(login);
    }

    if (gm) {
      const CWorld* world = gm->scene;
      const CPlayer* player = world ? world->player : nullptr;
      int px = 0;
      int py = 0;
      if (player) {
        WorldToCellCoords(world, player->render.position.x, player->render.position.z, px, py);
      }
      json pj;
      pj["aid"] = g_session.m_aid;
      pj["gid"] = g_session.m_gid;
      pj["name"] = SafeFixedCp1252ToUtf8(g_charInfo.name, sizeof(g_charInfo.name));
      const std::string mapRaw = SafeFixedCp1252ToUtf8(gm->mapName, sizeof(gm->mapName));
      pj["map"] = mapRaw;
      const char* disp = gm->mapName[0] ? g_session.GetMapDisplayName(gm->mapName) : nullptr;
      pj["map_display"] = disp ? Cp1252ToUtf8(disp) : "";
      pj["x"] = px;
      pj["y"] = py;
      if (player) {
        pj["world_pos"] = json::array({player->render.position.x, player->render.position.y, player->render.position.z});
        pj["screen_x"] = player->render.screenX;
        pj["screen_y"] = player->render.screenY;
        pj["state"] = player->render.state;
        pj["body_state"] = player->bodyState;
        pj["effect_state"] = player->effectState;
        pj["health_state"] = player->healthState;
        pj["riding"] = player->isRiding != 0;
      }
      pj["hp"] = g_session.hp;
      pj["max_hp"] = g_session.maxHp;
      pj["sp"] = g_session.m_sp;
      pj["max_sp"] = g_session.m_maxSp;
      pj["level"] = g_session.m_level;
      pj["job_level"] = g_session.m_jobLevel;
      pj["job"] = g_session.m_job;
      const char* jobName = g_session.GetJobName(static_cast<unsigned>(g_session.m_job), g_session.currentSex);
      pj["job_name"] = jobName ? Cp1252ToUtf8(jobName) : "";
      pj["zeny"] = g_session.m_zeny;
      pj["weight"] = g_session.m_weight;
      pj["max_weight"] = g_session.m_maxWeight;
      pj["skill_points"] = g_session.m_skillPoint;
      pj["status_points"] = g_session.m_statusPoint;
      pj["dead"] = gm->isPlayerDead != 0;
      pj["is_on_quest"] = gm->isOnQuest != 0;
      root["player"] = std::move(pj);

      if (gm->camera) {
        json cam;
        cam["pitch"] = gm->camera->camera.pitch;
        cam["yaw"] = gm->camera->camera.yaw;
        cam["distance"] = gm->camera->camera.distance;
        cam["target"] = json::array({gm->camera->camera.target.x, gm->camera->camera.target.y, gm->camera->camera.target.z});
        root["camera"] = std::move(cam);
      }

      // Actors sorted by cell distance from player.
      int maxActors = 100;
      const std::string maxActorsStr = QueryParam(query, "max_actors");
      if (!maxActorsStr.empty()) {
        const int parsed = std::atoi(maxActorsStr.c_str());
        if (parsed > 0 && parsed <= 500) {
          maxActors = parsed;
        }
      }
      struct ActorRow {
        int distSq = 0;
        json data;
      };
      std::vector<ActorRow> rows;
      if (world) {
        for (CGameActor* actor : world->actors) {
          if (!actor || actor == static_cast<const CGameActor*>(player)) {
            continue;
          }
          int ax = 0;
          int ay = 0;
          WorldToCellCoords(world, actor->render.position.x, actor->render.position.z, ax, ay);
          const int dx = ax - px;
          const int dy = ay - py;
          json aj;
          aj["aid"] = actor->render.accountId;
          aj["name"] = StripColorTags(Cp1252ToUtf8(actor->render.name));
          aj["object_type"] = static_cast<int>(actor->objectType);
          aj["type"] = ActorTypeName(actor->objectType);
          aj["job"] = actor->job;
          aj["level"] = static_cast<int>(actor->characterLevel);
          aj["x"] = ax;
          aj["y"] = ay;
          aj["dist"] = std::max(std::abs(dx), std::abs(dy));
          aj["screen_x"] = actor->render.screenX;
          aj["screen_y"] = actor->render.screenY;
          aj["visible"] = actor->render.visible != 0;
          aj["state"] = actor->render.state;
          aj["dead"] = actor->willBeDead != 0 || actor->render.state == ST_DEAD;
          if (actor->maxHp > 0) {
            aj["hp"] = actor->hasHp;
            aj["max_hp"] = actor->maxHp;
          }
          rows.push_back(ActorRow{dx * dx + dy * dy, std::move(aj)});
        }
      }
      std::sort(rows.begin(), rows.end(), [](const ActorRow& a, const ActorRow& b) { return a.distSq < b.distSq; });
      json actorsJson = json::array();
      const std::size_t limit = std::min<std::size_t>(rows.size(), static_cast<std::size_t>(maxActors));
      for (std::size_t i = 0; i < limit; ++i) {
        actorsJson.push_back(std::move(rows[i].data));
      }
      root["actors"] = std::move(actorsJson);

      // Ground items.
      json itemsJson = json::array();
      if (world) {
        for (CItem* item : world->items) {
          if (!item) {
            continue;
          }
          int ix = 0;
          int iy = 0;
          WorldToCellCoords(world, item->render.position.x, item->render.position.z, ix, iy);
          json ij;
          ij["aid"] = item->itemAid;
          ij["item_id"] = item->itemId;
          ij["name"] = Cp1252ToUtf8(item->name);
          ij["x"] = ix;
          ij["y"] = iy;
          ij["screen_x"] = item->render.screenX;
          ij["screen_y"] = item->render.screenY;
          itemsJson.push_back(std::move(ij));
        }
      }
      root["ground_items"] = std::move(itemsJson);

      // NPC dialog / menu / input state.
      json npc;
      UISayDialogWnd* sayWnd = g_windowMgr.sayDialogWnd ? g_windowMgr.sayDialogWnd : g_windowMgr.sayDialogOverlayWnd;
      if (sayWnd && sayWnd->geometry.visible) {
        json sj;
        sj["open"] = true;
        sj["npc_aid"] = sayWnd->m_responseId;
        sj["response_message"] = sayWnd->m_responseMessage;
        sj["has_next"] = sayWnd->m_responseMessage == MM_REQ_NEXT_SCRIPT;
        sj["has_close"] = sayWnd->m_responseMessage == MM_CLOSE_DIALOG;
        json lines = json::array();
        if (sayWnd->m_viewer) {
          for (const std::string& line : sayWnd->m_viewer->m_texts) {
            lines.push_back(StripColorTags(Cp1252ToUtf8(line)));
          }
        }
        sj["lines"] = std::move(lines);
        npc["say"] = std::move(sj);
      } else {
        npc["say"] = json::object({{"open", false}});
      }

      if (g_windowMgr.choose3Wnd && g_windowMgr.choose3Wnd->geometry.visible) {
        json mj;
        mj["open"] = true;
        mj["npc_aid"] = g_windowMgr.choose3Wnd->m_npcAid;
        json choices = json::array();
        if (g_windowMgr.choose3Wnd->m_list) {
          int idx = 1;
          for (const std::string& opt : g_windowMgr.choose3Wnd->m_list->lines) {
            choices.push_back(json::object({{"index", idx++}, {"text", StripColorTags(Cp1252ToUtf8(opt))}}));
          }
        }
        mj["choices"] = std::move(choices);
        npc["menu"] = std::move(mj);
      } else {
        npc["menu"] = json::object({{"open", false}});
      }

      if (g_windowMgr.npcEditDialogWnd && g_windowMgr.npcEditDialogWnd->geometry.visible) {
        npc["input"] = json::object({{"open", true}, {"kind", "number"}, {"npc_aid", g_windowMgr.npcEditDialogWnd->npcId}});
      } else if (g_windowMgr.npcTextEditDialogWnd && g_windowMgr.npcTextEditDialogWnd->geometry.visible) {
        npc["input"] = json::object({{"open", true}, {"kind", "text"}, {"npc_aid", g_windowMgr.npcTextEditDialogWnd->npcId}});
      } else {
        npc["input"] = json::object({{"open", false}});
      }
      root["npc_dialog"] = std::move(npc);

      // Active Yufa boss mechanics.
      const std::uint32_t now = timeGetTime();
      PruneExpiredBossEntries(now);
      json bossJson;
      json telegraphs = json::array();
      for (const auto& t : g_bossTelegraphs) {
        const std::uint32_t elapsed = now - t.receivedTick;
        const std::int64_t rem = static_cast<std::int64_t>(t.remaining) - static_cast<std::int64_t>(elapsed);
        telegraphs.push_back(json::object({
          {"id", t.id},
          {"source_aid", t.sourceAid},
          {"follow_aid", t.followAid},
          {"x", t.x},
          {"y", t.y},
          {"left", t.left},
          {"bottom", t.bottom},
          {"width", t.width},
          {"height", t.height},
          {"kind", t.kind},
          {"color", t.color},
          {"flags", t.flags},
          {"need", t.need},
          {"total_ms", t.total},
          {"remaining_ms", rem > 0 ? rem : 0},
          {"linger_ms", t.linger},
        }));
      }
      json marks = json::array();
      for (const auto& m : g_bossMarks) {
        marks.push_back(json::object({
          {"id", m.id},
          {"target_aid", m.targetAid},
          {"source_aid", m.sourceAid},
          {"type", m.type},
          {"color", m.color},
          {"param", m.param},
          {"param2", m.param2},
          {"duration_ms", m.duration},
        }));
      }
      json casts = json::array();
      for (const auto& c : g_bossCasts) {
        const std::uint32_t elapsed = now - c.receivedTick;
        const std::int64_t rem = static_cast<std::int64_t>(c.remaining) - static_cast<std::int64_t>(elapsed);
        casts.push_back(json::object({
          {"id", c.id},
          {"source_aid", c.sourceAid},
          {"type", c.type},
          {"flags", c.flags},
          {"color", c.color},
          {"progress", c.progress},
          {"total_ms", c.total},
          {"remaining_ms", rem > 0 ? rem : 0},
          {"text", c.text},
        }));
      }
      bossJson["telegraphs"] = std::move(telegraphs);
      bossJson["marks"] = std::move(marks);
      bossJson["casts"] = std::move(casts);
      root["boss"] = std::move(bossJson);
    }

    // Open modal message boxes (both messageBoxes and active Confirm modalWindows).
    json boxes = json::array();
    auto appendBox = [&boxes](UIMessageBox* box) {
      if (!box) {
        return;
      }
      boxes.push_back(json::object({
        {"caption", Cp1252ToUtf8(box->caption)},
        {"text", StripColorTags(Cp1252ToUtf8(box->messageText))},
        {"x", box->geometry.x},
        {"y", box->geometry.y},
        {"w", box->geometry.width},
        {"h", box->geometry.height},
        {"modal", box->modal != 0},
      }));
    };
    for (UIMessageBox* box : g_windowMgr.messageBoxes) {
      appendBox(box);
    }
    if (!g_windowMgr.modalWindows.empty()) {
      for (UIWindow* mw : g_windowMgr.modalWindows) {
        if (!mw) {
          continue;
        }
        if (mw == static_cast<UIWindow*>(g_windowMgr.replayMessageBoxWnd)) {
          appendBox(g_windowMgr.replayMessageBoxWnd);
        } else {
          boxes.push_back(json::object({
            {"caption", ""},
            {"text", "(modal window)"},
            {"x", mw->geometry.x},
            {"y", mw->geometry.y},
            {"w", mw->geometry.width},
            {"h", mw->geometry.height},
            {"modal", true},
          }));
        }
      }
    }
    root["message_boxes"] = std::move(boxes);

    // Visible UI windows (optional filter).
    if (QueryParam(query, "include_windows") != "0") {
      json wins = json::array();
      for (const auto& kv : g_windowMgr.windows) {
        UIWindow* w = kv.second;
        if (!w || !w->geometry.visible) {
          continue;
        }
        const int wid = static_cast<int>(kv.first);
        json wj;
        wj["id"] = wid;
        const char* wname = WindowIdName(wid);
        if (wname[0]) {
          wj["name"] = wname;
        }
        wj["x"] = w->geometry.x;
        wj["y"] = w->geometry.y;
        wj["w"] = w->geometry.width;
        wj["h"] = w->geometry.height;
        wj["focused"] = (g_windowMgr.inputWindow == w);
        wins.push_back(std::move(wj));
      }
      root["windows"] = std::move(wins);
    }

    // Recent chat & system notices.
    std::uint64_t sinceChat = 0;
    const std::string sinceStr = QueryParam(query, "since_chat");
    if (!sinceStr.empty()) {
      sinceChat = std::strtoull(sinceStr.c_str(), nullptr, 10);
    }
    json chatArr = json::array();
    for (const auto& line : g_chatLog) {
      if (line.seq > sinceChat) {
        chatArr.push_back(json::object({
          {"seq", line.seq},
          {"tick", line.tick},
          {"color", line.color},
          {"text", line.text},
        }));
      }
    }
    root["chat"] = std::move(chatArr);
    root["chat_seq"] = g_chatSeq;
    return root;
  }

  json BuildInventoryJson() {
    json root;
    root["ok"] = true;
    json items = json::array();
    for (const ITEM_INFO& it : g_session.m_inventoryItems) {
      json ij;
      ij["index"] = it.itemIndex;
      ij["item_id"] = it.GetItemId();
      ij["name"] = StripColorTags(Cp1252ToUtf8(it.displayName));
      ij["quantity"] = it.quantity;
      ij["type"] = it.itemType;
      ij["identified"] = it.identified != 0;
      ij["refine"] = it.refiningLevel;
      ij["location"] = it.location;
      ij["wear_location"] = it.wearLocation;
      items.push_back(std::move(ij));
    }
    root["items"] = std::move(items);

    json equipped = json::array();
    for (const ITEM_INFO& it : g_session.equippedItems) {
      if (it.itemIndex == 0 && it.GetItemId() == 0) {
        continue;
      }
      json ej;
      ej["index"] = it.itemIndex;
      ej["item_id"] = it.GetItemId();
      ej["name"] = StripColorTags(Cp1252ToUtf8(it.displayName));
      ej["refine"] = it.refiningLevel;
      ej["wear_location"] = it.wearLocation;
      equipped.push_back(std::move(ej));
    }
    root["equipped"] = std::move(equipped);
    return root;
  }

  json BuildSkillsJson() {
    json root;
    root["ok"] = true;
    json skills = json::array();
    for (const CSkillInfo& sk : g_session.m_skillBundle.skills) {
      json sj;
      sj["id"] = sk.id;
      sj["name"] = sk.name ? Cp1252ToUtf8(sk.name) : "";
      sj["level"] = sk.level;
      sj["sp_cost"] = sk.spCost;
      sj["range"] = sk.range;
      sj["type"] = sk.type;
      sj["available"] = sk.available != 0;
      sj["upgradable"] = sk.upgradable != 0;
      skills.push_back(std::move(sj));
    }
    root["skills"] = std::move(skills);
    return root;
  }

  // ---- Action executor (main thread) ----
  json ExecuteAction(const json& body) {
    const std::string action = body.contains("action") ? body["action"].as<std::string>() : "";
    if (action.empty()) {
      return json::object({{"ok", false}, {"error", "missing 'action'"}});
    }

    if (action == "login") {
      ClearAutoLogin("restarting");
      g_autoLogin.username = body.get_value_or<std::string>("username", "");
      g_autoLogin.password = body.get_value_or<std::string>("password", "");
      g_autoLogin.accountIndex = body.get_value_or<int>("account_index", 0);
      g_autoLogin.serverIndex = body.get_value_or<int>("server_index", 0);
      g_autoLogin.charSlot = body.get_value_or<int>("char_slot", 0);
      g_autoLogin.charName = body.get_value_or<std::string>("char_name", "");
      g_autoLogin.active = true;
      g_autoLogin.lastStepTick = 0;
      g_autoLogin.lastStatus = "armed";
      TickAutoLogin();
      return json::object({{"ok", true}, {"action", "login"}, {"status", g_autoLogin.lastStatus}});
    }

    if (action == "cancel_login") {
      ClearAutoLogin("cancelled");
      return json::object({{"ok", true}, {"action", "cancel_login"}});
    }

    if (action == "quit") {
      g_modeMgr.Quit();
      return json::object({{"ok", true}, {"action", "quit"}});
    }

    if (action == "mouse_move") {
      const int x = body.get_value_or<int>("x", 0);
      const int y = body.get_value_or<int>("y", 0);
      g_mouseSteps.push_back(MouseStep{x, y, 0, 0, 0, 1});
      return json::object({{"ok", true}, {"action", "mouse_move"}, {"x", x}, {"y", y}});
    }

    if (action == "click") {
      const int x = body.get_value_or<int>("x", 0);
      const int y = body.get_value_or<int>("y", 0);
      const std::string btn = body.get_value_or<std::string>("button", "left");
      const bool dbl = body.get_value_or<bool>("double", false);
      const std::uint8_t left = (btn == "right") ? 0 : 1;
      const std::uint8_t right = (btn == "right") ? 1 : 0;
      g_mouseSteps.push_back(MouseStep{x, y, 0, 0, 0, 1});
      g_mouseSteps.push_back(MouseStep{x, y, left, right, 0, 2});
      g_mouseSteps.push_back(MouseStep{x, y, 0, 0, 0, 1});
      if (dbl) {
        g_mouseSteps.push_back(MouseStep{x, y, left, right, 0, 2});
        g_mouseSteps.push_back(MouseStep{x, y, 0, 0, 0, 1});
      }
      return json::object({{"ok", true}, {"action", "click"}, {"x", x}, {"y", y}, {"button", btn}, {"double", dbl}});
    }

    if (action == "drag") {
      const int x1 = body.get_value_or<int>("x1", 0);
      const int y1 = body.get_value_or<int>("y1", 0);
      const int x2 = body.get_value_or<int>("x2", 0);
      const int y2 = body.get_value_or<int>("y2", 0);
      g_mouseSteps.push_back(MouseStep{x1, y1, 0, 0, 0, 1});
      g_mouseSteps.push_back(MouseStep{x1, y1, 1, 0, 0, 2});
      for (int i = 1; i <= 3; ++i) {
        const int ix = x1 + ((x2 - x1) * i) / 3;
        const int iy = y1 + ((y2 - y1) * i) / 3;
        g_mouseSteps.push_back(MouseStep{ix, iy, 1, 0, 0, 1});
      }
      g_mouseSteps.push_back(MouseStep{x2, y2, 0, 0, 0, 1});
      return json::object({{"ok", true}, {"action", "drag"}});
    }

    if (action == "wheel") {
      const int x = body.get_value_or<int>("x", g_mouse.x);
      const int y = body.get_value_or<int>("y", g_mouse.y);
      const int delta = body.get_value_or<int>("delta", -120);
      g_mouseSteps.push_back(MouseStep{x, y, 0, 0, delta, 1});
      return json::object({{"ok", true}, {"action", "wheel"}, {"delta", delta}});
    }

    if (action == "key") {
      if (!hWnd || !IsWindow(hWnd)) {
        return json::object({{"ok", false}, {"error", "game window not ready"}});
      }
      const int vk = body.get_value_or<int>("vk", 0);
      const std::string text = body.get_value_or<std::string>("text", "");
      if (vk > 0) {
        const UINT scan = MapVirtualKeyA(static_cast<UINT>(vk), MAPVK_VK_TO_VSC);
        const LPARAM downLp = 1 | (static_cast<LPARAM>(scan) << 16);
        const LPARAM upLp = 1 | (static_cast<LPARAM>(scan) << 16) | (1L << 30) | (1L << 31);
        SendMessageA(hWnd, WM_KEYDOWN, static_cast<WPARAM>(vk), downLp);
        SendMessageA(hWnd, WM_KEYUP, static_cast<WPARAM>(vk), upLp);
      }
      if (!text.empty()) {
        const std::string cp = Utf8ToCp1252(text);
        for (unsigned char ch : cp) {
          SendMessageA(hWnd, WM_CHAR, static_cast<WPARAM>(ch), 1);
        }
      }
      return json::object({{"ok", true}, {"action", "key"}, {"vk", vk}});
    }

    if (action == "dismiss_modal") {
      const bool accept = body.get_value_or<bool>("accept", true);
      if (!g_windowMgr.modalWindows.empty()) {
        g_windowMgr.modalResponse = accept ? ID_OK : ID_CANCEL;
        return json::object({{"ok", true}, {"action", "dismiss_modal"}, {"accept", accept}, {"kind", "modal"}});
      }
      if (g_windowMgr.messageBoxes.empty()) {
        return json::object({{"ok", false}, {"error", "no message box open"}});
      }
      UIMessageBox* box = g_windowMgr.messageBoxes.back();
      if (box) {
        box->SendMsg(nullptr, UM_COMMAND, accept ? ID_OK : ID_CANCEL, 0, 0, 0);
      }
      return json::object({{"ok", true}, {"action", "dismiss_modal"}, {"accept", accept}, {"kind", "box"}});
    }

    if (action == "window") {
      const int id = body.get_value_or<int>("id", -1);
      const bool show = body.get_value_or<bool>("show", true);
      if (id < 0) {
        return json::object({{"ok", false}, {"error", "missing window 'id'"}});
      }
      if (show) {
        g_windowMgr.ShowWindowById(id, 1);
      } else {
        g_windowMgr.CloseWindow(id);
      }
      return json::object({{"ok", true}, {"action", "window"}, {"id", id}, {"show", show}});
    }

    // Actions below require CGameMode (in-game).
    CGameMode* gm = g_modeMgr.GetGameMode();
    if (!gm) {
      return json::object({{"ok", false}, {"error", "client is not in game mode"}});
    }

    if (action == "chat") {
      const std::string utf8 = body.get_value_or<std::string>("text", "");
      if (utf8.empty()) {
        return json::object({{"ok", false}, {"error", "missing 'text'"}});
      }
      const std::string cp = Utf8ToCp1252(utf8);
      std::string parts[3];
      int talkType = 0;
      const int offset = g_session.GetTalkType(cp.c_str(), &talkType, parts);
      if (offset != -1) {
        g_windowMgr.chatInputText = cp.c_str() + offset;
      } else {
        g_windowMgr.chatInputText = cp;
      }
      gm->SendMsg(MM_PROCESS_TALK_TYPE, talkType, reinterpret_cast<int>(parts), 0, 0);
      return json::object({{"ok", true}, {"action", "chat"}, {"talk_type", talkType}});
    }

    if (action == "move") {
      const int x = body.get_value_or<int>("x", -1);
      const int y = body.get_value_or<int>("y", -1);
      if (x < 0 || y < 0) {
        return json::object({{"ok", false}, {"error", "invalid coordinates"}});
      }
      gm->SendMsg(MM_REQUEST_MOVE, x, y, 0, 0);
      return json::object({{"ok", true}, {"action", "move"}, {"x", x}, {"y", y}});
    }

    if (action == "npc_talk") {
      std::uint32_t aid = body.get_value_or<std::uint32_t>("aid", 0);
      if (aid == 0 && body.contains("name") && gm->scene) {
        const std::string needle = ToLowerAscii(body["name"].as<std::string>());
        int bestDistSq = 0x7FFFFFFF;
        int px = 0;
        int py = 0;
        if (gm->scene->player) {
          WorldToCellCoords(gm->scene, gm->scene->player->render.position.x, gm->scene->player->render.position.z, px, py);
        }
        for (CGameActor* actor : gm->scene->actors) {
          if (!actor) {
            continue;
          }
          const std::string aname = ToLowerAscii(StripColorTags(Cp1252ToUtf8(actor->render.name)));
          if (aname.find(needle) != std::string::npos) {
            int ax = 0;
            int ay = 0;
            WorldToCellCoords(gm->scene, actor->render.position.x, actor->render.position.z, ax, ay);
            const int d2 = (ax - px) * (ax - px) + (ay - py) * (ay - py);
            if (d2 < bestDistSq) {
              bestDistSq = d2;
              aid = actor->render.accountId;
            }
          }
        }
      }
      if (aid == 0) {
        return json::object({{"ok", false}, {"error", "npc not found"}});
      }
      std::uint32_t req[3] = {aid, 0, 0};
      gm->SendMsg(MM_CONTACTNPC, reinterpret_cast<int>(req), 0, 0, 0);
      return json::object({{"ok", true}, {"action", "npc_talk"}, {"aid", aid}});
    }

    if (action == "npc_next") {
      UISayDialogWnd* sayWnd = g_windowMgr.sayDialogWnd ? g_windowMgr.sayDialogWnd : g_windowMgr.sayDialogOverlayWnd;
      if (!sayWnd) {
        return json::object({{"ok", false}, {"error", "no npc dialog open"}});
      }
      g_session.m_itemSendTick = 0;  // avoid 300ms UI click throttle during scripted tests
      sayWnd->SendMsg(nullptr, UM_COMMAND, ID_NEXT, 0, 0, 0);
      return json::object({{"ok", true}, {"action", "npc_next"}, {"npc_aid", sayWnd->m_responseId}});
    }

    if (action == "npc_close") {
      UISayDialogWnd* sayWnd = g_windowMgr.sayDialogWnd ? g_windowMgr.sayDialogWnd : g_windowMgr.sayDialogOverlayWnd;
      const int npcAid = body.get_value_or<int>("npc_aid", sayWnd ? sayWnd->m_responseId : 0);
      if (npcAid == 0) {
        return json::object({{"ok", false}, {"error", "no npc dialog open"}});
      }
      gm->SendMsg(MM_CLOSE_DIALOG, npcAid, 0, 0, 0);
      return json::object({{"ok", true}, {"action", "npc_close"}, {"npc_aid", npcAid}});
    }

    if (action == "npc_menu") {
      UIChoose3Wnd* wnd = g_windowMgr.choose3Wnd;
      if (!wnd) {
        return json::object({{"ok", false}, {"error", "no npc menu open"}});
      }
      int index = body.get_value_or<int>("index", 0);
      if (body.get_value_or<bool>("cancel", false)) {
        index = 255;
      } else if (index == 0 && body.contains("text") && wnd->m_list) {
        const std::string needle = ToLowerAscii(body["text"].as<std::string>());
        int i = 1;
        for (const std::string& opt : wnd->m_list->lines) {
          if (ToLowerAscii(StripColorTags(Cp1252ToUtf8(opt))).find(needle) != std::string::npos) {
            index = i;
            break;
          }
          ++i;
        }
      }
      if (index <= 0) {
        return json::object({{"ok", false}, {"error", "menu option not found"}});
      }
      const int npcAid = wnd->m_npcAid;
      g_windowMgr.CloseWindow(WID_CHOOSEWND);
      gm->SendMsg(MM_CHOOSE_MENU, index, npcAid, 0, 0);
      return json::object({{"ok", true}, {"action", "npc_menu"}, {"index", index}, {"npc_aid", npcAid}});
    }

    if (action == "npc_input") {
      if (body.contains("number") && g_windowMgr.npcEditDialogWnd) {
        const int npcAid = g_windowMgr.npcEditDialogWnd->npcId;
        const int num = body["number"].as<int>();
        g_windowMgr.CloseWindow(WID_NPCEDITDIALOGWND);
        gm->SendMsg(MM_SEND_NUMBER_TO_NPC, npcAid, num, 0, 0);
        return json::object({{"ok", true}, {"action", "npc_input"}, {"kind", "number"}, {"value", num}});
      }
      if (body.contains("text") && g_windowMgr.npcTextEditDialogWnd) {
        const int npcAid = g_windowMgr.npcTextEditDialogWnd->npcId;
        const std::string cp = Utf8ToCp1252(body["text"].as<std::string>());
        g_windowMgr.CloseWindow(WID_NPCTEXTEDITDIALOGWND);
        gm->SendMsg(MM_SEND_TEXT_TO_NPC, npcAid, reinterpret_cast<int>(cp.c_str()), 0, 0);
        return json::object({{"ok", true}, {"action", "npc_input"}, {"kind", "text"}});
      }
      return json::object({{"ok", false}, {"error", "no matching npc input dialog open"}});
    }

    if (action == "attack") {
      const std::uint32_t aid = body.get_value_or<std::uint32_t>("aid", 0);
      const bool continuous = body.get_value_or<bool>("continuous", true);
      if (aid == 0) {
        return json::object({{"ok", false}, {"error", "missing target 'aid'"}});
      }
      gm->SendMsg(MM_REQUEST_ACT, continuous ? 7 : 0, static_cast<int>(aid), 0, 0);
      return json::object({{"ok", true}, {"action", "attack"}, {"aid", aid}, {"continuous", continuous}});
    }

    if (action == "sit") {
      gm->SendMsg(MM_REQUEST_ACT, 2, 0, 0, 0);
      return json::object({{"ok", true}, {"action", "sit"}});
    }

    if (action == "stand") {
      gm->SendMsg(MM_REQUEST_ACT, 3, 0, 0, 0);
      return json::object({{"ok", true}, {"action", "stand"}});
    }

    if (action == "skill") {
      const int skillId = body.get_value_or<int>("id", 0);
      const int level = body.get_value_or<int>("level", 0);
      if (skillId <= 0) {
        return json::object({{"ok", false}, {"error", "missing skill 'id'"}});
      }
      if (body.contains("x") && body.contains("y")) {
        int req[4] = {skillId, body["x"].as<int>(), body["y"].as<int>(), level};
        gm->SendMsg(MM_USE_SKILL_TOGROUND, reinterpret_cast<int>(req), 0, 0, 0);
        return json::object({{"ok", true}, {"action", "skill"}, {"mode", "ground"}, {"id", skillId}, {"x", req[1]}, {"y", req[2]}});
      }
      const std::uint32_t targetAid = body.get_value_or<std::uint32_t>("target_aid", g_session.m_aid);
      gm->SendMsg(MM_USE_SKILL, skillId, static_cast<int>(targetAid), level, 0);
      return json::object({{"ok", true}, {"action", "skill"}, {"mode", "target"}, {"id", skillId}, {"target_aid", targetAid}});
    }

    if (action == "use_item") {
      std::uint32_t idx = body.get_value_or<std::uint32_t>("index", 0);
      if (idx == 0 && body.contains("item_id")) {
        const int wantId = body["item_id"].as<int>();
        for (const ITEM_INFO& it : g_session.m_inventoryItems) {
          if (it.GetItemId() == wantId) {
            idx = it.itemIndex;
            break;
          }
        }
      }
      if (idx == 0) {
        return json::object({{"ok", false}, {"error", "item not found in inventory"}});
      }
      gm->SendMsg(MM_USEITEM, static_cast<int>(idx), 0, 0, 0);
      return json::object({{"ok", true}, {"action", "use_item"}, {"index", idx}});
    }

    if (action == "pickup") {
      const std::uint32_t aid = body.get_value_or<std::uint32_t>("aid", 0);
      if (aid == 0) {
        return json::object({{"ok", false}, {"error", "missing ground item 'aid'"}});
      }
      gm->SendMsg(MM_ITEMPICKUP, static_cast<int>(aid), 0, 0, 0);
      return json::object({{"ok", true}, {"action", "pickup"}, {"aid", aid}});
    }

    if (action == "camera") {
      if (!gm->camera) {
        return json::object({{"ok", false}, {"error", "camera unavailable"}});
      }
      if (body.contains("pitch")) {
        const float pitch = static_cast<float>(body["pitch"].as<double>());
        gm->camera->camera.pitch = pitch;
        gm->camera->camera.desiredPitch = pitch;
      }
      if (body.contains("yaw")) {
        const float yaw = static_cast<float>(body["yaw"].as<double>());
        gm->camera->camera.yaw = yaw;
        gm->camera->camera.desiredYaw = yaw;
      }
      if (body.contains("distance")) {
        const float dist = static_cast<float>(body["distance"].as<double>());
        gm->camera->camera.distance = dist;
        gm->camera->camera.desiredDistance = dist;
        g_cameraDistance = dist;
      }
      return json::object({
        {"ok", true},
        {"action", "camera"},
        {"pitch", gm->camera->camera.pitch},
        {"yaw", gm->camera->camera.yaw},
        {"distance", gm->camera->camera.distance},
      });
    }

    return json::object({{"ok", false}, {"error", "unknown action: " + action}});
  }

  // ---- Main-thread HTTP router ----
  void HandleHttpRequestOnMainThread(const HttpRequest& req, HttpResponse& resp) {
    if (req.method == "GET" && req.path == "/state") {
      resp.status = 200;
      resp.body = BuildStateJson(req.query).to_string();
      return;
    }
    if (req.method == "GET" && req.path == "/inventory") {
      resp.status = 200;
      resp.body = BuildInventoryJson().to_string();
      return;
    }
    if (req.method == "GET" && req.path == "/skills") {
      resp.status = 200;
      resp.body = BuildSkillsJson().to_string();
      return;
    }
    if (req.method == "GET" && req.path == "/screenshot") {
      const bool asBmp = QueryParam(req.query, "format") == "bmp";
      std::string bytes;
      if (!CaptureScreenshot(asBmp, bytes)) {
        resp.status = 503;
        resp.contentType = "application/json; charset=utf-8";
        resp.body = "{\"ok\":false,\"error\":\"screenshot capture failed\"}";
        return;
      }
      resp.status = 200;
      resp.contentType = asBmp ? "image/bmp" : "image/png";
      resp.body = std::move(bytes);
      return;
    }
    if (req.method == "POST" && req.path == "/screenshot") {
      std::string outPath;
      try {
        if (!req.body.empty()) {
          const json body = json::parse(req.body);
          outPath = body.get_value_or<std::string>("path", "");
        }
      } catch (const std::exception& e) {
        resp.status = 400;
        json err = json::object({{"ok", false}, {"error", std::string("invalid JSON: ") + e.what()}});
        resp.body = err.to_string();
        return;
      }
      if (outPath.empty()) {
        resp.status = 400;
        resp.body = "{\"ok\":false,\"error\":\"missing 'path'\"}";
        return;
      }
      std::string bytes;
      if (!CaptureScreenshot(false, bytes)) {
        resp.status = 503;
        resp.body = "{\"ok\":false,\"error\":\"screenshot capture failed\"}";
        return;
      }
      const int wlen = MultiByteToWideChar(CP_UTF8, 0, outPath.c_str(), -1, nullptr, 0);
      std::wstring widePath(static_cast<std::size_t>(wlen > 0 ? wlen - 1 : 0), L'\0');
      if (wlen > 1) {
        MultiByteToWideChar(CP_UTF8, 0, outPath.c_str(), -1, widePath.data(), wlen - 1);
      }
      const std::wstring tmpPath = widePath + L".tmp";
      HANDLE fh = CreateFileW(tmpPath.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
      if (fh == INVALID_HANDLE_VALUE) {
        resp.status = 500;
        resp.body = "{\"ok\":false,\"error\":\"failed to open screenshot output path\"}";
        return;
      }
      DWORD written = 0;
      const BOOL wrote = WriteFile(fh, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr);
      CloseHandle(fh);
      if (!wrote || written != bytes.size() || !MoveFileExW(tmpPath.c_str(), widePath.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(tmpPath.c_str());
        resp.status = 500;
        resp.body = "{\"ok\":false,\"error\":\"failed to write screenshot file\"}";
        return;
      }
      json ok = json::object({
        {"ok", true},
        {"path", outPath},
        {"bytes", static_cast<std::uint64_t>(bytes.size())},
        {"width", g_offscreenWidth ? static_cast<int>(g_offscreenWidth) : g_windowMgr.screenWidth},
        {"height", g_offscreenHeight ? static_cast<int>(g_offscreenHeight) : g_windowMgr.screenHeight},
      });
      resp.status = 200;
      resp.body = ok.to_string();
      return;
    }
    if (req.method == "POST" && req.path == "/action") {
      try {
        const json body = json::parse(req.body);
        const json result = ExecuteAction(body);
        resp.status = result.get_value_or<bool>("ok", false) ? 200 : 400;
        resp.body = result.to_string();
      } catch (const std::exception& e) {
        resp.status = 400;
        json err = json::object({{"ok", false}, {"error", std::string("invalid JSON: ") + e.what()}});
        resp.body = err.to_string();
      }
      return;
    }
    resp.status = 404;
    resp.body = "{\"ok\":false,\"error\":\"not found\"}";
  }

  // ---- Hook detours ----
  struct ModeHook : CMode {
    void TakeScreenshotDetour() {
      (this->*g_origTakeScreenshot)();

      if (!g_initializedRuntime) {
        g_initializedRuntime = true;
        StartServer(g_configuredPort, g_host);
      }

      ++g_frameCount;
      const char* modeName = g_modeMgr.GetGameMode() ? "game" : (g_modeMgr.GetLoginMode() ? "login" : "unknown");
      UpdateHealthSnapshot(modeName, g_frameCount);
      TickAutoLogin();
      // Keep /screenshot queued for the pre-Present hook on DX9 so D3DSWAPEFFECT_DISCARD never blanks it.
      DrainPendingRequests(&HandleHttpRequestOnMainThread, g_dx9Device == nullptr);
    }
  };

  struct RendererDX9Hook : CRendererDX9 {
    bool DrawDetour() {
      g_dx9Device = this->nativeDevice;
      if (!g_initializedRuntime || !this->nativeDevice || !HasPendingScreenshot()) {
        return (this->*g_origDrawDX9)();
      }
      IDirect3DDevice9* dev = this->nativeDevice;
      IDirect3DSurface9* origRT = nullptr;
      IDirect3DTexture9* offTex = nullptr;
      IDirect3DSurface9* offRT = nullptr;
      bool redirected = false;
      if (SUCCEEDED(dev->GetRenderTarget(0, &origRT)) && origRT) {
        D3DSURFACE_DESC desc{};
        if (SUCCEEDED(origRT->GetDesc(&desc)) && desc.Width > 0 && desc.Height > 0) {
          if (SUCCEEDED(dev->CreateTexture(desc.Width, desc.Height, 1, D3DUSAGE_RENDERTARGET, D3DFMT_X8R8G8B8, D3DPOOL_DEFAULT, &offTex, nullptr)) &&
              offTex && SUCCEEDED(offTex->GetSurfaceLevel(0, &offRT)) && offRT) {
            if (SUCCEEDED(dev->SetRenderTarget(0, offRT))) {
              dev->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER, 0xFF000000u, 1.0f, 0);
              redirected = true;
            }
          }
        }
      }
      const HRESULT savedLastPresent = this->device ? this->device->lastPresent : D3D_OK;
      if (redirected && this->device && savedLastPresent == S_PRESENT_OCCLUDED) {
        // Offscreen render-target capture does not present to the occluded swapchain; allow DrawQueues() to render.
        this->device->lastPresent = D3D_OK;
      }
      const bool drawn = (this->*g_origDrawDX9)();
      if (redirected && this->device && savedLastPresent == S_PRESENT_OCCLUDED) {
        this->device->lastPresent = savedLastPresent;
      }
      if (redirected) {
        g_offscreenPng.clear();
        D3DSURFACE_DESC offDesc{};
        if (SUCCEEDED(offRT->GetDesc(&offDesc))) {
          g_offscreenWidth = offDesc.Width;
          g_offscreenHeight = offDesc.Height;
        }
        CaptureDx9SurfacePng(dev, offRT, g_offscreenPng);
        dev->SetRenderTarget(0, origRT);
        if (savedLastPresent == D3D_OK) {
          dev->StretchRect(offRT, nullptr, origRT, nullptr, D3DTEXF_NONE);
        }
      }
      if (offRT) offRT->Release();
      if (offTex) offTex->Release();
      if (origRT) origRT->Release();
      if (redirected && !g_offscreenPng.empty()) {
        DrainPendingRequests(&HandleHttpRequestOnMainThread, true);
      }
      return drawn;
    }

    void PresentDetour(bool option) {
      g_dx9Device = this->nativeDevice;
      if (g_initializedRuntime) {
        g_inPrePresent = true;
        // On DX9, DrawDetour handles /screenshot via the offscreen RT (works even during S_PRESENT_OCCLUDED).
        DrainPendingRequests(&HandleHttpRequestOnMainThread, g_origDrawDX9 == nullptr);
        g_inPrePresent = false;
      }
      (this->*g_origPresentDX9)(option);
    }
  };

  struct RendererDX7Hook : CRendererDX7 {
    void PresentDetour(bool option) {
      if (g_initializedRuntime) {
        g_inPrePresent = true;
        DrainPendingRequests(&HandleHttpRequestOnMainThread);
        g_inPrePresent = false;
      }
      (this->*g_origPresentDX7)(option);
    }
  };

  struct MouseHook : CMouse {
    void UpdateDetour() {
      if (!g_mouseSteps.empty()) {
        this->active = 1;
        MouseStep& step = g_mouseSteps.front();
        this->pendingX = step.x;
        this->pendingY = step.y;
        this->pendingButtons[0] = step.left;
        this->pendingButtons[1] = step.right;
        if (step.wheel != 0) {
          this->pendingWheel = step.wheel;
          step.wheel = 0;
        }
        if (--step.framesLeft <= 0) {
          g_mouseSteps.pop_front();
        }
      }
      (this->*g_origMouseUpdate)();
      // Also drain non-screenshot bridge calls here so UIWindowMgr::Confirm modal loops stay responsive.
      if (g_initializedRuntime) {
        DrainPendingRequests(&HandleHttpRequestOnMainThread, false);
      }
    }
  };

  struct WindowMgrHook : UIWindowMgr {
    int SendNoticeDetour(int selector, std::intptr_t a, std::intptr_t b, std::intptr_t c, std::intptr_t d, std::intptr_t e) {
      if ((selector == UIM_PUSHINTOCHATHISTORY || selector == UIM_PUSHINTOCHATHISTORY2) && a != 0) {
        const char* raw = reinterpret_cast<const char*>(a);
        if (raw[0] != '\0' && std::strcmp(raw, "No Msg") != 0 && std::strcmp(raw, "NO MSG") != 0) {
          ChatLine line;
          line.seq = ++g_chatSeq;
          line.tick = timeGetTime();
          line.color = b ? static_cast<std::uint32_t>(b) : 0xFFFFFFU;
          line.text = StripColorTags(Cp1252ToUtf8(raw));
          if (g_chatLog.size() >= kMaxChatLines) {
            g_chatLog.pop_front();
          }
          g_chatLog.push_back(std::move(line));
        }
      }
      return (this->*g_origSendNotice)(selector, a, b, c, d, e);
    }
  };
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  if (host->version < 6) {
    host->Log("%s: needs RoPluginHost API 6 for settings, found %u", kName, host->version);
    return false;
  }
  g_host = host;

  bool enabled = host->SettingBool(kName, "Enabled");
  int port = static_cast<int>(host->SettingInt(kName, "Port"));
  char envPort[32]{};
  const DWORD envLen = GetEnvironmentVariableA("YUFA_PLAYTEST_PORT", envPort, sizeof(envPort));
  if (envLen > 0 && envLen < sizeof(envPort)) {
    const int parsed = std::atoi(envPort);
    if (parsed >= 1024 && parsed <= 65535) {
      enabled = true;
      port = parsed;
    }
  }

  if (!enabled) {
    host->Log("%s: bridge off, nothing to do (set Enabled=true or YUFA_PLAYTEST_PORT)", kName);
    return true;
  }

  g_configuredPort = port;
  host->Log("%s: armed for http://127.0.0.1:%d", kName, g_configuredPort);

  const bool coreOk =
    ro::Hook(host, &CMode::TakeScreenshot, &ModeHook::TakeScreenshotDetour, g_origTakeScreenshot, kName) &&
    ro::Hook(host, &CMouse::Update, &MouseHook::UpdateDetour, g_origMouseUpdate, kName) &&
    ro::Hook(host, &UIWindowMgr::SendNotice, &WindowMgrHook::SendNoticeDetour, g_origSendNotice, kName);
  if (!coreOk) {
    return false;
  }

  // DX9 offscreen render-target hook (captures cleanly even when the desktop is locked or window is occluded)
  // plus pre-Present hooks for DX9/DX7.
  ro::HookVirtual(host, "?Draw@CRendererDX9@@UAE_NXZ", &RendererDX9Hook::DrawDetour, g_origDrawDX9, kName);
  ro::HookVirtual(host, "?Present@CRendererDX9@@UAEX_N@Z", &RendererDX9Hook::PresentDetour, g_origPresentDX9, kName);
  ro::HookVirtual(host, "?Present@CRendererDX7@@UAEX_N@Z", &RendererDX7Hook::PresentDetour, g_origPresentDX7, kName);

  // Boss hooks are Yufa-specific; hook them when present in the exe.
  ro::Hook(host, &boss::ReceiveTelegraph, &BossTelegraphDetour, g_origBossTelegraph, kName);
  ro::Hook(host, &boss::ReceiveMark, &BossMarkDetour, g_origBossMark, kName);
  ro::Hook(host, &boss::ReceiveCast, &BossCastDetour, g_origBossCast, kName);
  ro::Hook(host, &boss::ReceiveUpdate, &BossUpdateDetour, g_origBossUpdate, kName);
  ro::Hook(host, &boss::Clear, &BossClearDetour, g_origBossClear, kName);
  return true;
}
