// The game around a window, as far as a window needs it: the state WinMain and the game mode leave behind (archives,
// language, a screen size, a mode, the character's job), one step of input, and the screen the windows are drawn on.
//
// Stand-ins: game functions that a window reaches and that must answer here without the rest of the game. They are
// hooked like a plugin hooks (PluginHost.cpp), first, so they sit where the game's code would run and the plugins'
// own detours still run in front of them.
#include "Preview.h"

#include "Archive/PakRegistry.h"
#include "Contents/Items/ItemDescription.h"
#include "Network/Connection/Connection.h"
#include "Client/Input/Mouse.h"
#include "Client/Mode/CGameMode.h"
#include "Client/Mode/ModeMgr.h"
#include "Client/Session/Session.h"
#include "Contents/Configuration/ServiceConfiguration.h"
#include "Contents/Skin/SkinMgr.h"
#include "Network/TextEncoding.h"
#include "Render/DeviceContext/DCBitmap.h"
#include "Render/Renderer.h"
#include "Script/LuaScript.h"
#include "UI/Text/UITransBalloonText.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIRegisterMgr.h"
#include "UI/Window/UIWindowMgr.h"
#include "Utility/Hash/GGHashMgr.h"
#include "Utility/Lexicon/LexiconBoundary.h"
#include "Yufa/AuraLoot/AuraLootConfig.h"
#include "Yufa/AuraLoot/AuraLootWnd.h"
#include "Yufa/Talent/TalentData.h"
#include "Yufa/Talent/TalentWnd.h"

#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <set>

void InitializeLanguage();
void ImportMessageTable();

namespace preview {
  std::vector<int> g_replayAnswers;
  std::vector<int> g_givenAnswers;

  namespace {
    std::string ReadFile(const std::string& path) {
      std::string text;
      if (FILE* file = std::fopen(path.c_str(), "rb")) {
        char buffer[4096];
        for (std::size_t read; (read = std::fread(buffer, 1, sizeof(buffer), file)) > 0;) {
          text.append(buffer, read);
        }
        std::fclose(file);
      }
      return text;
    }

    bool FileExists(const std::string& path) {
      const DWORD attributes = GetFileAttributesA(path.c_str());
      return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    }

    // The text of the first <tag>…</tag> of an XML file, without its spaces.
    std::string TagText(const std::string& xml, const char* tag) {
      const std::string open = std::string("<") + tag + ">";
      const std::size_t begin = xml.find(open);
      const std::size_t end = xml.find(std::string("</") + tag + ">", begin);
      if (begin == std::string::npos || end == std::string::npos) {
        return {};
      }
      std::string text = xml.substr(begin + open.size(), end - begin - open.size());
      text.erase(0, text.find_first_not_of(" \t\r\n"));
      text.erase(text.find_last_not_of(" \t\r\n") + 1);
      return text;
    }

    // The archives of the client's data.ini, the first named searched first (PakRegistry::Add puts each new one in
    // front), or data.grf alone without that file.
    std::vector<std::string> ArchiveNames() {
      char names[4096] = {};
      char path[MAX_PATH];
      GetCurrentDirectoryA(sizeof(path), path);
      const std::string ini = std::string(path) + "\\data.ini";
      std::vector<std::string> archives;
      if (GetPrivateProfileSectionA("Data", names, sizeof(names), ini.c_str()) > 0) {
        for (const char* entry = names; *entry != '\0'; entry += std::strlen(entry) + 1) {
          if (const char* value = std::strchr(entry, '=')) {
            archives.push_back(value + 1);
          }
        }
      } else {
        archives.push_back("data.grf");
      }
      return archives;
    }

    // Opening the client's archives (gigabytes, with an index of every file) takes most of a start, and a window
    // needs a few dozen files of them. What was read from the archives is kept in build/preview/cache (the files, and
    // the names asked for that are in no archive), for as long as the archives are the same files, and the archives
    // are opened only when something is asked that the cache does not know.
    class ArchiveCache {
    public:
      void Start() {
        this->m_directory = g_options.stateDir + "\\cache\\";
        std::string stamp;
        for (const std::string& archive : ArchiveNames()) {
          WIN32_FILE_ATTRIBUTE_DATA data = {};
          GetFileAttributesExA(archive.c_str(), GetFileExInfoStandard, &data);
          char line[400];
          std::snprintf(line, sizeof(line), "%s %lu %lu %lu\n", archive.c_str(), data.nFileSizeHigh, data.nFileSizeLow, data.ftLastWriteTime.dwLowDateTime);
          stamp += line;
        }
        if (ReadFile(this->m_directory + "archives.txt") != stamp) {
          // Other archives than the cache was made from: start it again.
          SHFILEOPSTRUCTA remove = {};
          const std::string from = g_options.stateDir + "\\cache" + std::string(2, '\0');
          remove.wFunc = FO_DELETE;
          remove.pFrom = from.c_str();
          remove.fFlags = FOF_NO_UI;
          SHFileOperationA(&remove);
          CreateDirectoryA((g_options.stateDir + "\\cache").c_str(), nullptr);
          WriteFile(this->m_directory + "archives.txt", stamp.data(), stamp.size());
        }
        std::string absent = ReadFile(this->m_directory + "absent.txt");
        for (std::size_t begin = 0, end; (end = absent.find('\n', begin)) != std::string::npos; begin = end + 1) {
          this->m_absent.insert(absent.substr(begin, end - begin));
        }
      }

      std::string Path(const char* filename) const {
        return this->m_directory + filename;
      }

      bool Absent(const char* filename) const {
        return this->m_absent.find(Key(filename)) != this->m_absent.end();
      }

      void SetAbsent(const char* filename) {
        if (this->m_absent.insert(Key(filename)).second) {
          if (FILE* file = std::fopen((this->m_directory + "absent.txt").c_str(), "ab")) {
            std::fprintf(file, "%s\n", Key(filename).c_str());
            std::fclose(file);
          }
        }
      }

      void Keep(const char* filename, const void* data, std::size_t size) {
        const std::string path = this->Path(filename);
        SHCreateDirectoryExA(nullptr, path.substr(0, path.find_last_of("\\/")).c_str(), nullptr);
        WriteFile(path, data, size);
      }

      void OpenArchives() {
        if (this->m_opened) {
          return;
        }
        this->m_opened = true;
        const std::vector<std::string> archives = ArchiveNames();
        for (auto archive = archives.rbegin(); archive != archives.rend(); ++archive) {
          const bool opened = FileExists(*archive) && g_pakRegistry.Add(archive->c_str());
          Log("preview: archive %s %s", archive->c_str(), opened ? "opened" : "not found or not opened");
        }
      }

    private:
      static std::string Key(const char* filename) {
        std::string key = filename;
        for (char& letter : key) {
          letter = letter == '/' ? '\\' : static_cast<char>(std::tolower(static_cast<unsigned char>(letter)));
        }
        return key;
      }

      static void WriteFile(const std::string& path, const void* data, std::size_t size) {
        if (FILE* file = std::fopen(path.c_str(), "wb")) {
          std::fwrite(data, 1, size, file);
          std::fclose(file);
        }
      }

      std::string m_directory;
      std::set<std::string> m_absent;
      bool m_opened = false;
    };
    ArchiveCache g_cache;

    // A resource is read from the plugin's own data folder first (art being worked on), then from the client's data
    // folder, then from the client's archives: the order the client has with the ReadDataFolderFirst plugin, which
    // a client with loose plugin art runs.
    struct ArchiveStandIn : PakRegistry {
      void* ReadStandIn(const char* filename, std::uint32_t* size, bool looseOnly) {
        const std::string own = g_options.pluginDir + "\\" + filename;
        if (FileExists(own)) {
          return this->ReadLooseResource(own.c_str(), size);
        }
        if (FileExists(filename)) {
          return this->ReadLooseResource(filename, size);
        }
        if (looseOnly || g_cache.Absent(filename)) {
          return nullptr;
        }
        if (FileExists(g_cache.Path(filename))) {
          return this->ReadLooseResource(g_cache.Path(filename).c_str(), size);
        }
        g_cache.OpenArchives();
        void* data = this->ReadArchive(filename, size);
        if (data != nullptr) {
          g_cache.Keep(filename, data, *size);
        } else {
          g_cache.SetAbsent(filename);
        }
        return data;
      }

      bool ExistsStandIn(const char* filename, bool looseOnly) const {
        if (FileExists(g_options.pluginDir + "\\" + filename) || FileExists(filename)) {
          return true;
        }
        if (looseOnly || g_cache.Absent(filename)) {
          return false;
        }
        if (FileExists(g_cache.Path(filename))) {
          return true;
        }
        // Not known yet: reading it settles it, and keeps the file for the read that follows a yes.
        std::uint32_t size = 0;
        void* data = const_cast<ArchiveStandIn*>(this)->ReadStandIn(filename, &size, false);
        if (data != nullptr) {
          const_cast<ArchiveStandIn*>(this)->Free(data);
        }
        return data != nullptr;
      }
    };

    // GameGuard's list of Gravity's own files: nothing to check a preview against.
    struct HashStandIn : CGGHashMgr {
      bool VerifyFileStandIn(const char*) {
        return true;
      }
      bool VerifyBufferStandIn(const char*, const unsigned char*, unsigned int) {
        return true;
      }
    };

    // The Thai word list, which InitializeLanguage loads for every service.
    struct LexiconStandIn : LexiconBoundary {
      bool InitializeStandIn() {
        return true;
      }
    };

    // The window positions of the last session (data the game keeps in its UI info file): none here.
    struct RegisterStandIn : CUIRegisterMgr {
      void LoadStandIn() {}
    };

    struct SessionStandIn : CSession {
      void SetJobStandIn(int job) {
        this->m_job = job;
      }
      // A chat line no plugin took: in the game it is a command of the game's, or something to say.
      int GetTalkTypeStandIn(const char* text, int* talkType, std::string*) {
        // The talent and aura loot commands are the game's own in Projeto Yufa's client: CSession::GetTalkType asks
        // them first.
        if (talents::RunChatCommand(text) || auraloot::RunChatCommand(text)) {
          *talkType = -1;
          return -1;
        }
        Log("preview: \"%s\" is not a command of the plugins in the preview", text);
        *talkType = 0;
        return 0;
      }
      char* ConvertTooltipTextStandIn(const char* source, char* output) const {
        return std::strcpy(output, source);
      }
    };

    // The game's Lua scripts (hotkeys, skill tables) are not loaded: every call fails, as for a missing function.
    struct LuaStandIn : LuaScript {
      bool CallStandIn(std::string, const char*, ...) {
        return false;
      }
    };

    struct WindowMgrStandIn : UIWindowMgr {
      // The game's message box, run to its answer: asked with a Windows one.
      int ConfirmStandIn(const char* text, int type, int, int, int, const char*, int, int, unsigned char) {
        int answer;
        if (!g_replayAnswers.empty()) {
          answer = g_replayAnswers.front();
          g_replayAnswers.erase(g_replayAnswers.begin());
        } else if (!g_options.shot.empty()) {
          // A capture has nobody to ask: yes.
          answer = type == 2 ? ID_YES : ID_OK;
        } else {
          const int count = MultiByteToWideChar(1252, 0, text, -1, nullptr, 0);
          std::wstring wide(count > 0 ? count : 1, L'\0');
          MultiByteToWideChar(1252, 0, text, -1, wide.data(), count);
          const UINT buttons = type == 2 ? MB_YESNO : MB_OK;
          const int chosen = MessageBoxW(GetActiveWindow(), wide.c_str(), L"The game's message box", buttons | MB_ICONQUESTION);
          answer = chosen == IDYES ? ID_YES : chosen == IDNO ? ID_NO : ID_OK;
        }
        g_givenAnswers.push_back(answer);
        return answer;
      }

      // Notices to the game's own windows: a line for the chat window is shown under the screen, the rest have no
      // window to go to.
      int SendNoticeStandIn(int selector, std::intptr_t a, std::intptr_t, std::intptr_t, std::intptr_t, std::intptr_t) {
        if (selector == UIM_PUSHINTOCHATHISTORY && a != 0) {
          Log("chat: %s", reinterpret_cast<const char*>(a));
        }
        return 0;
      }
    };

    // A few items for the windows that look items up by name (the aura loot window), as the game has them once it
    // read its item tables: the preview does not read them.
    void AddSampleItems() {
      struct Sample {
        int id;
        const char* name;
      };
      // Windows-1252, as the Brazilian client's tables are.
      static const Sample kSamples[] = {
        {501, "Po\xe7\xe3o Vermelha"}, {502, "Po\xe7\xe3o Laranja"}, {503, "Po\xe7\xe3o Amarela"}, {504, "Po\xe7\xe3o Branca"},
        {505, "Po\xe7\xe3o Azul"},     {512, "Ma\xe7\xe3"},           {601, "Asa de Mosca"},          {602, "Asa de Borboleta"},
        {909, "Jellopy"},              {984, "Oridecon"},             {985, "Elunium"},               {1101, "Espada"},
        {2301, "Roupas de Algod\xe3o"}, {4001, "Carta Poring"},        {4004, "Carta Drops"},          {7041, "Pena Fina"},
      };
      for (const Sample& sample : kSamples) {
        ITEM_DESC& description = g_itemDescriptions[sample.id];
        description.identifiedName = sample.name;
        description.unidentifiedName = sample.name;
      }
    }

    bool InstallStandIns() {
      return StandIn(&PakRegistry::Read, &ArchiveStandIn::ReadStandIn) &&
             StandIn(&PakRegistry::Exists, &ArchiveStandIn::ExistsStandIn) &&
             StandIn(&CGGHashMgr::VerifyFile, &HashStandIn::VerifyFileStandIn) &&
             StandIn(&CGGHashMgr::VerifyBuffer, &HashStandIn::VerifyBufferStandIn) &&
             StandIn(&LexiconBoundary::InitializeLexicon, &LexiconStandIn::InitializeStandIn) &&
             StandIn(&CUIRegisterMgr::Load, &RegisterStandIn::LoadStandIn) &&
             StandIn(&CSession::SetJob, &SessionStandIn::SetJobStandIn) &&
             StandIn(&CSession::GetTalkType, &SessionStandIn::GetTalkTypeStandIn) &&
             StandIn(&CSession::ConvertTooltipText, &SessionStandIn::ConvertTooltipTextStandIn) &&
             StandIn(&LuaScript::Call, &LuaStandIn::CallStandIn) &&
             StandIn(&UIWindowMgr::Confirm, &WindowMgrStandIn::ConfirmStandIn) &&
             StandIn(&UIWindowMgr::SendNotice, &WindowMgrStandIn::SendNoticeStandIn);
    }

    template <class Body>
    void Guarded(const char* during, Body body) {
      try {
        body();
      } catch (const MissingGameCode& missing) {
        Report(missing, during);
      }
    }
  }

  unsigned TextCodePage() {
    return g_textCodePage != 0 ? g_textCodePage : 1252;
  }

  bool StartGame() {
    Started();
    if (!InstallStandIns()) {
      return false;
    }
    ApplyHooks();
    // WinMain: the service type is clientinfo.xml's langtype (the ClientInfo plugin), then InitializeLanguage.
    const std::string langtype = TagText(ReadFile("data\\clientinfo.xml"), "langtype");
    g_serviceType = langtype.empty() ? 0 : std::atoi(langtype.c_str());
    InitializeLanguage();
    Log("preview: langtype %d (%s), text code page %u", g_serviceType, langtype.empty() ? "no data\\clientinfo.xml, the game's default" : "data\\clientinfo.xml",
        g_textCodePage);
    g_cache.Start();
    // The player's choice of skin, which the game reads from its saved options: none, the basic skin.
    g_skinInfo.selected = -1;

    // A renderer only for the size of its screen, which windows ask to place themselves.
    g_renderer = static_cast<CRenderer*>(std::calloc(1, sizeof(CRenderer)));
    g_renderer->viewport.width = g_options.width;
    g_renderer->viewport.height = g_options.height;

    // In game: a game mode, of which only CMode's part (the tooltip) is alive.
    void* mode = std::calloc(1, sizeof(CGameMode));
    g_modeMgr.currentMode = new (mode) CMode();
    g_modeMgr.state = 1;
    g_modeMgr.running = 1;

    // The game's own texts (msgstringtable.csv), for the game's windows a plugin opens.
    try {
      ImportMessageTable();
    } catch (const MissingGameCode& missing) {
      Log("preview: the game's message table is not loaded (%s is not in the preview): its texts read NO MSG", Undecorate(missing.name.c_str()).c_str());
    }

    bool started = false;
    Guarded("starting", [&] {
      AddSampleItems();
      started = StartPlugins();
      // InitializeManagers, then choosing a character.
      Singleton<CUIRegisterMgr>::GetInstance()->Load();
      g_session.SetJob(g_options.job);
    });
    return started;
  }

  void SetJob(int job) {
    Guarded("changing job", [&] { g_session.SetJob(job); });
  }

  void SampleTalents() {
    Guarded("sample talents", [&] {
      const talents::LineState lines[] = {{1, false, 20, 12}, {3, false, 6, 0}, {4, true, 0, 0}};
      const talents::Entry entries[] = {{1101, 3}, {1102, 3}, {1103, 3}, {1104, 1}, {1201, 2}};
      talents::StateChanged(talents::SetState(lines, 3, entries, 5).treesChanged);
    });
  }

  void RunChatLine(const char* text) {
    Guarded(text, [&] {
      int talkType = 0;
      std::string parts[4];
      g_session.GetTalkType(text, &talkType, parts);
    });
  }

  void ProcessWindows() {
    Guarded("processing the windows", [&] { g_windowMgr.UpdateFrameWindows(); });
  }

  void StepMouse(int x, int y, int left, int right, int wheel) {
    g_mouse.x = x;
    g_mouse.y = y;
    g_mouse.buttons[0] = left;
    g_mouse.buttons[1] = right;
    g_mouse.wheel = wheel;
    Guarded("mouse input", [&] {
      g_windowMgr.ProcessMouse();
      g_modeMgr.currentMode->ExpireTooltip();
    });
  }

  namespace {
    // A window's surface becomes a 15-bit texture with one bit of alpha (CDCBitmap::UpdateCache, A1R5G5B5): every
    // pixel loses its low three bits per channel, and what is magenta after that is transparent (CTextureDX9's
    // upload compares the converted colour), so a nearly magenta pixel is transparent too.
    inline unsigned TexturePixel(unsigned pixel) {
      const unsigned red = (pixel >> 19) & 31;
      const unsigned green = (pixel >> 11) & 31;
      const unsigned blue = (pixel >> 3) & 31;
      return ((red << 3 | red >> 2) << 16) | ((green << 3 | green >> 2) << 8) | (blue << 3 | blue >> 2);
    }

    // DrawAlphaRectangle: a rectangle of one colour blended over the screen by its alpha.
    void BlendRectangle(unsigned* pixels, int width, int height, const BalloonRectangle& box) {
      const unsigned alpha = box.color >> 24;
      for (int y = std::max(box.y, 0); y < std::min(box.y + box.height, height); ++y) {
        for (int x = std::max(box.x, 0); x < std::min(box.x + box.width, width); ++x) {
          unsigned& pixel = pixels[y * width + x];
          unsigned blended = 0;
          for (int shift = 0; shift < 24; shift += 8) {
            const unsigned under = (pixel >> shift) & 255;
            const unsigned over = (box.color >> shift) & 255;
            blended |= ((under * (255 - alpha) + over * alpha) / 255) << shift;
          }
          pixel = blended;
        }
      }
    }

    void DrawSurface(unsigned* pixels, int width, int height, UIWindow* window) {
      CDCBitmap* surface = static_cast<CDCBitmap*>(window->geometry.surface);
      if (surface == nullptr || surface->m_bitmap.pixels == nullptr) {
        return;
      }
      const int surfaceWidth = static_cast<int>(surface->m_bitmap.width);
      const int surfaceHeight = static_cast<int>(surface->m_bitmap.height);
      for (int row = 0; row < std::min(window->geometry.height, surfaceHeight); ++row) {
        const int y = window->geometry.y + row;
        if (y < 0 || y >= height) {
          continue;
        }
        for (int column = 0; column < std::min(window->geometry.width, surfaceWidth); ++column) {
          const int x = window->geometry.x + column;
          const unsigned pixel = surface->m_bitmap.pixels[row * surfaceWidth + column];
          if (x >= 0 && x < width && (pixel & 0x00F8F8F8u) != 0x00F800F8u) {
            pixels[y * width + x] = TexturePixel(pixel);
          }
        }
      }
    }
  }

  // UIWindowMgr::DrawWindows, with the screen in memory instead of textures on the back buffer.
  void DrawScreen(unsigned* pixels, int width, int height) {
    Guarded("drawing", [&] {
      for (UIWindow* window : g_windowMgr.rendered) {
        if (window->geometry.visible == 0) {
          continue;
        }
        window->Update(0);
        BalloonRectangle box;
        if (window->GetTransBoxInfo(&box)) {
          BlendRectangle(pixels, width, height, box);
        }
        DrawSurface(pixels, width, height, window);
      }
    });
  }
}

// The connection to the server, which the preview does not start (Network/Connection is not among its objects, so
// these are the only definitions): what a window sends is written under the screen. The aura loot settings
// (CZ_AURALOOT_CONFIG) are answered as Projeto Yufa's server answers them, with the same settings
// (ZC_AURALOOT_CONFIG), so that the window shows a change as in the game.
CRagConnection& GetRagConnection() {
  static void* connection = std::calloc(1, sizeof(CRagConnection));
  return *static_cast<CRagConnection*>(connection);
}

bool CConnection::Send(int bytes, const void* data) {
  const unsigned char* packet = static_cast<const unsigned char*>(data);
  const int id = bytes >= 2 ? packet[0] | (packet[1] << 8) : -1;
  preview::Log("preview: sent packet 0x%04x, %d bytes", id, bytes);
  if (id == auraloot::config::kConfigSend && bytes >= 8) {
    // 0e06 len.W flags.B categories.B count.W {id.L collect.B}* -> 0e07 len.W flags.B categories.B max.W count.W ...
    const int length = bytes + 2;
    std::vector<unsigned char> answer(length);
    answer[0] = static_cast<unsigned char>(auraloot::config::kConfig & 0xFF);
    answer[1] = static_cast<unsigned char>(auraloot::config::kConfig >> 8);
    answer[2] = static_cast<unsigned char>(length & 0xFF);
    answer[3] = static_cast<unsigned char>(length >> 8);
    answer[4] = packet[4];
    answer[5] = packet[5];
    answer[6] = 64;
    answer[7] = 0;
    std::memcpy(answer.data() + 8, packet + 6, bytes - 6);
    auraloot::config::Receive(answer.data(), static_cast<unsigned>(length));
  }
  return true;
}

// The skill descriptions' file watch (rodecomp/Source/Yufa/Skill), which UIWindowMgr::UpdateFrameWindows calls every
// frame, and is told when the talents change: the preview has no skill descriptions.
namespace skilltext {
  void WatchFiles() {}
  void TalentsChanged() {}
}

// An item's icon (rodecomp/Source/UI/Shop/ItemDrawing.cpp), whose path the game's session finds from the item
// tables the preview does not read: a grey square in its place.
void UIWindow::DrawItemIconFromId(int x, int y, const char*, unsigned char) {
  this->FillRegion(x + 2, y + 2, 20, 20, 0xC8C8C8);
  this->DrawRectOutline(x + 2, y + 2, 20, 20, 0x969696);
}
