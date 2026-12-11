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
#include "Resource/Bitmap/BitmapResource.h"
#include "Resource/Bitmap/TextureNames.h"
#include "Resource/ResourceMgr.h"
#include "Resource/Sprites/ActionResource.h"
#include "Resource/Sprites/SpriteResource.h"
#include "Script/LuaScript.h"
#include "UI/Text/UITransBalloonText.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIRegisterMgr.h"
#include "UI/Window/UIWindowMgr.h"
#include "Utility/Hash/GGHashMgr.h"
#include "Utility/Lexicon/LexiconBoundary.h"
#include "Yufa/AuraLoot/AuraLootConfig.h"
#include "Yufa/Boss/BossHud.h"
#include "Yufa/AuraLoot/AuraLootWnd.h"
#include "Yufa/Database/DatabaseData.h"
#include "Yufa/Database/DatabaseWnd.h"
#include "Yufa/PerfHud/PerfHud.h"
#include "Yufa/Settings/SettingsWnd.h"
#include "Yufa/Talent/TalentData.h"
#include "Yufa/Talent/TalentWnd.h"

#include <windows.h>

#include <shellapi.h>
#include <shlobj.h>

#include <algorithm>
#include <cctype>
#include <climits>
#include <cstdint>
#include <cstring>
#include <iterator>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <set>

void InitializeLanguage();
void ImportMessageTable();

namespace preview {
  // SettingsWindow.cpp.
  void PrepareSettingsWindow();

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
        // The talent, aura loot and database commands are the game's own in Projeto Yufa's client:
        // CSession::GetTalkType asks them first.
        if (talents::RunChatCommand(text) || auraloot::RunChatCommand(text) || yufadb::wnd::RunChatCommand(text)) {
          *talkType = -1;
          return -1;
        }
        // The settings window has no command in the game (the Esc menu opens it): "/settings" opens it here.
        if (_stricmp(text, "/settings") == 0) {
          PrepareSettingsWindow();
          settingswnd::Toggle();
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

    // A sprite in a window (UIWindow::DrawActionSprite, the monster pictures of the database window): the game draws it
    // through the renderer's atlas of textures, which the preview does not have. Here its first frame is decoded and
    // fitted in the box (made smaller, never larger) with the nearest pixels: close to the game, not the same.
    struct SpriteStandIn : UIWindow {
      void DrawActionSpriteStandIn(const CSprRes* sprite, const CActRes* action, int x, int y, int width, int height, int, bool,
                                   const CBitmapRes*) {
        if (sprite == nullptr || action == nullptr || width <= 0 || height <= 0 || action->FrameCount(0) == 0) {
          return;
        }
        const ActionFrame& frame = action->Frame(0, 0);
        const auto usable = [&](const SpriteFrameCell& cell) {
          return cell.image >= 0 && cell.imageType == 0 && cell.image < static_cast<int>(sprite->images[0].size()) &&
                 sprite->images[0][cell.image] != nullptr;
        };
        int left = INT_MAX;
        int top = INT_MAX;
        int right = INT_MIN;
        int bottom = INT_MIN;
        for (int index = 0; index < frame.cellCount; ++index) {
          const SpriteFrameCell& cell = frame.Cell(index);
          if (!usable(cell)) {
            continue;
          }
          const SpriteRleImage& image = *sprite->images[0][cell.image];
          left = std::min(left, cell.x - image.width / 2);
          top = std::min(top, cell.y - image.height / 2);
          right = std::max(right, cell.x - image.width / 2 + image.width);
          bottom = std::max(bottom, cell.y - image.height / 2 + image.height);
        }
        if (left >= right || top >= bottom) {
          return;
        }
        const float scale = std::min(1.0f, std::min(static_cast<float>(width) / static_cast<float>(right - left),
                                                     static_cast<float>(height) / static_cast<float>(bottom - top)));
        const int offsetX = (width - static_cast<int>(static_cast<float>(right - left) * scale)) / 2;
        const int offsetY = (height - static_cast<int>(static_cast<float>(bottom - top) * scale)) / 2;
        std::vector<std::uint32_t> pixels(static_cast<std::size_t>(width * height), 0xFFFF00FF);
        for (int index = 0; index < frame.cellCount; ++index) {
          const SpriteFrameCell& cell = frame.Cell(index);
          if (!usable(cell)) {
            continue;
          }
          const SpriteRleImage& image = *sprite->images[0][cell.image];
          const int count = image.width * image.height;
          std::vector<std::uint8_t> indices(static_cast<std::size_t>(count), 0);
          const std::uint8_t* run = image.runs;
          for (int at = 0; run != nullptr && at < count;) {
            const std::uint8_t value = *run++;
            if (value == 0) {
              at += std::max<int>(1, *run++);
            } else {
              indices[at++] = value;
            }
          }
          for (int row = 0; row < image.height; ++row) {
            for (int column = 0; column < image.width; ++column) {
              const std::uint8_t value = indices[row * image.width + column];
              if (value == 0) {
                continue;
              }
              const int sourceX = cell.x - image.width / 2 + (cell.mirrored ? image.width - 1 - column : column) - left;
              const int sourceY = cell.y - image.height / 2 + row - top;
              const int targetX = offsetX + static_cast<int>(static_cast<float>(sourceX) * scale);
              const int targetY = offsetY + static_cast<int>(static_cast<float>(sourceY) * scale);
              if (targetX >= 0 && targetY >= 0 && targetX < width && targetY < height) {
                // The palette is packed for the game's 16-bit textures (A1R5G5B5); the window surface is 32-bit.
                const std::uint32_t packed = sprite->palette[value];
                const std::uint32_t red = ((packed >> 10) & 31) << 3;
                const std::uint32_t green = ((packed >> 5) & 31) << 3;
                const std::uint32_t blue = (packed & 31) << 3;
                pixels[targetY * width + targetX] = (red << 16) | (green << 8) | blue;
              }
            }
          }
        }
        this->geometry.surface->Copy(x, y, width, height, pixels.data(), 1);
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
             StandIn(&UIWindow::DrawActionSprite, &SpriteStandIn::DrawActionSpriteStandIn) &&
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

  void OpenInventory() {
    Guarded("open the inventory", [] { g_windowMgr.EnsureWindow(WID_ITEMWND); });
  }

  void SampleBoss(int step) {
    Guarded("sample boss texts", [&] {
      // Texts as the server sends them: in the client's code page.
      static const char kBurst[] = "Explos\xE3o S\xEDsmica";
      static const char kUltimate[] = "Cataclismo";
      static const char kBanner[] = "Interrompam o Cataclismo!";
      static const char kSeal[] = "Selo Arcano";
      static const char kTowers[] = "Fiquem nas torres";
      constexpr std::uint32_t kBoss = 110000001;
      if (step == 1) {
        boss::hud::Show(1, kBoss, boss::hud::kCastBar, false, 2, 0, 3500, 2200, kBurst, sizeof(kBurst) - 1);
      } else if (step == 2) {
        boss::hud::Show(2, kBoss, boss::hud::kCastBar, true, 1, 45, 10000, 7400, kUltimate, sizeof(kUltimate) - 1);
        boss::hud::Show(3, 0, boss::hud::kCastBanner, false, 1, 0, 10000, 10000, kBanner, sizeof(kBanner) - 1);
        boss::hud::Show(4, kBoss, boss::hud::kCastEnrage, false, 1, 0, 60000, 47000, "", 0);
      } else if (step == 3) {
        boss::hud::Update(2, boss::hud::kUpdateInterrupt, 0);
      } else if (step == 4) {
        // Two towers cast together, and another cast of the same boss: two rows, the first for both towers.
        boss::hud::Show(5, kBoss, boss::hud::kCastBar, false, 5, 0, 7000, 4100, kSeal, sizeof(kSeal) - 1);
        boss::hud::Show(6, kBoss, boss::hud::kCastBar, false, 5, 0, 7000, 4100, kSeal, sizeof(kSeal) - 1);
        boss::hud::Show(7, kBoss, boss::hud::kCastBar, false, 6, 0, 5000, 600, kBurst, sizeof(kBurst) - 1);
        boss::hud::Show(8, 0, boss::hud::kCastBanner, false, 5, 0, 10000, 10000, kTowers, sizeof(kTowers) - 1);
      } else if (step == 5) {
        boss::hud::Update(5, boss::hud::kUpdateResolve, 0);
        boss::hud::Update(6, boss::hud::kUpdateResolve, 0);
      } else {
        boss::hud::Clear();
      }
    });
  }

  void SamplePerf(int style, bool graph) {
    Guarded("sample FPS and ping", [&] { perfhud::ShowSample(style, graph); });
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

    // What a window's own DrawTransBox asked DrawAlphaRectangle for, until DrawScreen blends it.
    std::vector<BalloonRectangle> g_alphaRectangles;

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
        } else if (window->GetCustomTransBoxInfo(&box)) {
          g_alphaRectangles.clear();
          window->DrawTransBox();
          for (const BalloonRectangle& plate : g_alphaRectangles) {
            BlendRectangle(pixels, width, height, plate);
          }
          g_alphaRectangles.clear();
        }
        DrawSurface(pixels, width, height, window);
      }
    });
  }
}

// Sample answers to the database window's requests (CZ_YUFADB_REQ), in the layouts of Projeto Yufa's server
// (src/map/yufadb.hpp): a few monsters and maps, so that the window shows its list and pages as in the game.
namespace {
  struct SampleBytes {
    std::vector<unsigned char> data;
    void U8(unsigned value) {
      this->data.push_back(static_cast<unsigned char>(value));
    }
    void U16(unsigned value) {
      this->U8(value & 0xFF);
      this->U8((value >> 8) & 0xFF);
    }
    void U32(std::uint32_t value) {
      this->U16(value & 0xFFFF);
      this->U16(value >> 16);
    }
    void Str(const char* text) {
      const std::size_t length = std::strlen(text);
      this->U8(static_cast<unsigned>(length));
      this->data.insert(this->data.end(), text, text + length);
    }
    void Fixed(const char* text, std::size_t size) {
      const std::size_t length = std::min(std::strlen(text), size);
      this->data.insert(this->data.end(), text, text + length);
      this->data.insert(this->data.end(), size - length, 0);
    }
  };

  // The packet `id` with `body` after its length.
  void ReceiveSample(int id, const SampleBytes& body, void (*receive)(const void*, unsigned)) {
    SampleBytes packet;
    packet.U16(static_cast<unsigned>(id));
    packet.U16(static_cast<unsigned>(body.data.size() + 4));
    packet.data.insert(packet.data.end(), body.data.begin(), body.data.end());
    receive(packet.data.data(), static_cast<unsigned>(packet.data.size()));
  }

  struct SampleMob {
    std::uint32_t id;
    int level;
    int bossType;
    bool spawns;
    // Windows-1252, as the server sends them.
    const char* name;
    const char* otherName;
  };
  const SampleMob kSampleMobs[] = {
    {1002, 1, 0, true, "Poring", ""},
    {1007, 2, 0, true, "Fabre", ""},
    {1063, 3, 0, true, "Lunatic", ""},
    {1113, 3, 0, true, "Drops", ""},
    {1031, 14, 0, true, "Poporing", ""},
    {1023, 24, 0, true, "Orc Guerreiro", "Orc Warrior"},
    {1090, 42, 1, true, "Mastering", ""},
    {1086, 65, 2, true, "Besouro-Ladr\xe3o Dourado", "Golden Thief Bug"},
    {1039, 81, 2, true, "Bafom\xe9", "Baphomet"},
    {1242, 23, 0, false, "Marin", ""},
  };

  struct SampleMap {
    const char* name;
    int monsters;
    int kinds;
    int low;
    int high;
    unsigned flags;
  };
  const SampleMap kSampleMaps[] = {
    {"prontera", 0, 0, 0, 0, yufadb::kFlagTown},
    {"prt_fild07", 80, 4, 1, 3, 0},
    {"prt_fild08", 121, 5, 1, 42, 0},
    {"gef_dun02", 60, 6, 25, 81, yufadb::kFlagNoMemo},
    {"prt_maze03", 50, 3, 30, 81, yufadb::kFlagNoTeleport | yufadb::kFlagNoMemo},
  };

  void AnswerDatabase(const unsigned char* request) {
    const unsigned type = request[2];
    const std::uint32_t mobId = request[3] | (request[4] << 8) | (request[5] << 16) | (static_cast<std::uint32_t>(request[6]) << 24);
    char map[17] = {};
    std::memcpy(map, request + 7, 16);
    if (type == 0) {
      SampleBytes mobs;
      mobs.U8(0);
      mobs.U8(0);
      mobs.U16(static_cast<unsigned>(std::size(kSampleMobs)));
      for (const SampleMob& mob : kSampleMobs) {
        mobs.U32(mob.id);
        mobs.U16(static_cast<unsigned>(mob.level));
        mobs.U8(static_cast<unsigned>(mob.bossType));
        mobs.U8(mob.spawns ? 1 : 0);
        mobs.U16(mob.id);
        mobs.Str(mob.name);
        mobs.Str(mob.otherName);
      }
      ReceiveSample(yufadb::kIndex, mobs, yufadb::net::ReceiveIndex);
      SampleBytes maps;
      maps.U8(1);
      maps.U8(1);
      maps.U16(static_cast<unsigned>(std::size(kSampleMaps)));
      for (const SampleMap& sample : kSampleMaps) {
        maps.Str(sample.name);
        maps.U16(static_cast<unsigned>(sample.monsters));
        maps.U8(static_cast<unsigned>(sample.kinds));
        maps.U16(static_cast<unsigned>(sample.low));
        maps.U16(static_cast<unsigned>(sample.high));
        maps.U16(sample.flags);
      }
      ReceiveSample(yufadb::kIndex, maps, yufadb::net::ReceiveIndex);
    } else if (type == 1) {
      const SampleMob* mob = nullptr;
      for (const SampleMob& sample : kSampleMobs) {
        if (sample.id == mobId) {
          mob = &sample;
        }
      }
      SampleBytes page;
      page.U8(mob != nullptr ? 0 : 1);
      page.U32(mobId);
      if (mob != nullptr) {
        const unsigned level = static_cast<unsigned>(mob->level);
        page.U16(level);
        page.U32(50 + level * level * 40);
        page.U32(level * 10);
        page.U32(level * level * 3 + 2);
        page.U32(level * level * 2 + 1);
        page.U32(mob->bossType == 2 ? level * level * 50 : 0);
        page.U16(level * 7 + 7);
        page.U16(level * 9 + 10);
        page.U16(level / 3);
        page.U16(level / 5);
        for (int stat = 0; stat < 6; ++stat) {
          page.U16(level / 2 + static_cast<unsigned>(stat));
        }
        page.U16(level + 170);
        page.U16(level + 1 + 20);
        page.U8(1);
        page.U8(10);
        page.U8(12);
        page.U8(mob->bossType == 2 ? 2 : 1);
        page.U8(mob->id == 1039 ? 6 : 3);
        page.U8(mob->id == 1039 ? 7 : 1);
        page.U8(mob->id == 1039 ? 3 : 1);
        page.U16(400);
        page.U16(1872);
        page.U16(672);
        page.U16(480);
        page.U32(mob->bossType != 0 ? 0x6200000u | 0x85 : 0x81);
        page.U8(static_cast<unsigned>(mob->bossType));
        page.Str(mob->name);
        page.Str(mob->otherName);
        const struct {
          std::uint32_t item;
          unsigned rate;
        } drops[] = {{909, 7000}, {512, 1000}, {501, 500}, {601, 150}, {7041, 85}, {4001, 1}};
        page.U8(static_cast<unsigned>(std::size(drops)));
        for (const auto& drop : drops) {
          page.U32(drop.item);
          page.U16(drop.rate);
          page.U8(drop.item == 4001 ? 1 : 0);
        }
        if (mob->bossType == 2) {
          page.U8(2);
          page.U32(984);
          page.U16(5500);
          page.U32(985);
          page.U16(3000);
        } else {
          page.U8(0);
        }
        if (mob->spawns) {
          page.U16(3);
          page.Str("prt_fild08");
          page.U16(70);
          page.U32(5000);
          page.U32(0);
          page.Str("prt_fild07");
          page.U16(20);
          page.U32(60000);
          page.U32(30000);
          page.Str("gef_dun02");
          page.U16(1);
          page.U32(7200000);
          page.U32(600000);
        } else {
          page.U16(0);
        }
      }
      ReceiveSample(yufadb::kMobPage, page, yufadb::net::ReceiveMob);
    } else if (type == 2) {
      const SampleMap* sample = nullptr;
      for (const SampleMap& known : kSampleMaps) {
        if (_stricmp(known.name, map) == 0) {
          sample = &known;
        }
      }
      SampleBytes page;
      page.U8(sample != nullptr ? 0 : 1);
      page.Fixed(map, 16);
      if (sample != nullptr) {
        page.U16(400);
        page.U16(360);
        page.U16(sample->flags);
        page.U16(100);
        page.U16(100);
        const struct {
          std::uint32_t mob;
          unsigned amount;
          std::uint32_t delay;
          std::uint32_t variance;
          int x;
          int y;
          int xs;
          int ys;
          bool boss;
        } spawns[] = {
          {1002, 70, 5000, 0, 0, 0, -1, -1, false},
          {1007, 30, 5000, 0, 200, 200, 50, 40, false},
          {1063, 15, 60000, 30000, 100, 300, 20, 20, false},
          {1063, 5, 5000, 0, 320, 80, 15, 10, false},
          {1113, 4, 5000, 0, 50, 50, 0, 0, false},
          {1090, 1, 1800000, 600000, 300, 120, 30, 30, true},
        };
        if (sample->monsters > 0) {
          page.U16(static_cast<unsigned>(std::size(spawns)));
          for (const auto& spawn : spawns) {
            page.U32(spawn.mob);
            page.U16(spawn.amount);
            page.U32(spawn.delay);
            page.U32(spawn.variance);
            page.U16(static_cast<unsigned>(spawn.x));
            page.U16(static_cast<unsigned>(spawn.y));
            page.U16(static_cast<unsigned>(spawn.xs));
            page.U16(static_cast<unsigned>(spawn.ys));
            page.U8(spawn.boss ? 1 : 0);
          }
        } else {
          page.U16(0);
        }
        page.U8(3);
        page.Str("prontera");
        page.Str("prt_fild07");
        page.Str("prt_fild09");
      }
      ReceiveSample(yufadb::kMapPage, page, yufadb::net::ReceiveMap);
    }
  }
}

// The client's names for maps (its map name table, which the preview does not read): those of the sample maps.
const char* CSession::GetMapDisplayName(const char* mapName) {
  static const char* const kNames[][2] = {
    {"prontera.rsw", "Prontera"},
    {"prt_fild07.rsw", "Campos de Prontera"},
    {"prt_fild08.rsw", "Campos de Prontera"},
    {"gef_dun02.rsw", "Torre de Geffen"},
  };
  for (const auto& name : kNames) {
    if (mapName != nullptr && _stricmp(name[0], mapName) == 0) {
      return name[1];
    }
  }
  return "";
}

// The client's names for the classes of the sample monsters (its job name tables, which the preview does not read):
// the names of their sprite files.
const char* CSession::GetJobName(unsigned job, int) {
  static const struct {
    unsigned job;
    const char* name;
  } kNames[] = {
    {1002, "poring"},    {1007, "fabre"},     {1063, "lunatic"},      {1113, "drops"},      {1031, "poporing"},
    {1023, "orc_warrior"}, {1090, "mastering"}, {1086, "golden_bug"}, {1039, "baphomet"}, {1242, "marin"},
  };
  for (const auto& entry : kNames) {
    if (entry.job == job) {
      return entry.name;
    }
  }
  return "";
}

bool CSession::IsNpcJob(int job) const {
  return (job >= 45 && job < 1000) || (job >= 10001 && job <= 19998);
}

// The inventory window (!inventory) asks the session what the character carries: nothing, in the preview.
int CSession::CountDistinctCostumeItems() const {
  return 0;
}

int CSession::CountDistinctEquippedItems() const {
  return 0;
}

// The connection to the server, which the preview does not start (Network/Connection is not among its objects, so
// these are the only definitions): what a window sends is written under the screen. The aura loot settings
// (CZ_AURALOOT_CONFIG) are answered as Projeto Yufa's server answers them, with the same settings
// (ZC_AURALOOT_CONFIG), so that the window shows a change as in the game; the database window's requests
// (CZ_YUFADB_REQ) with sample data.
// The game queues a translucent rectangle for the frame (Render/Primitives/AlphaRectangle): here it is kept for
// DrawScreen, which blends it under the window that asked.
void DrawAlphaRectangle(int x, int y, int width, int height, std::uint32_t color) {
  BalloonRectangle plate = {};
  plate.x = x;
  plate.y = y;
  plate.width = width;
  plate.height = height;
  plate.color = color;
  preview::g_alphaRectangles.push_back(plate);
}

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
  if (id == yufadb::kRequest && bytes >= 23) {
    AnswerDatabase(packet);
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

// An empty item slot of the inventory, from the same unit: the game's own bitmap.
void UIWindow::DrawItemSlotFrame(int x, int y) {
  this->DrawBitmap(x, y, static_cast<CBitmapRes*>(ResourceMgr::Instance().Load(Resolve("\xC0\xAF\xC0\xFA\xC0\xCE\xC5\xCD\xC6\xE4\xC0\xCC\xBD\xBA\\basic_interface\\itemwin_mid.bmp"))), false);
}
