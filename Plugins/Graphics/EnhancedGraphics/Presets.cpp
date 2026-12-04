#include "Presets.h"

#include "Network/TextEncoding.h"

#include <windows.h>

#include <cstdio>
#include <cstring>
#include <vector>

#define L10N(portuguese, english) {{u8##portuguese, u8##english}}

namespace enhanced::presets {
  namespace {
    namespace lang = talents::lang;

    constexpr lang::Text kEmptyName = L10N("Digite um nome para a predefinição.", "Type a name for the preset.");
    constexpr lang::Text kBuiltInName = L10N("Esse nome é de uma predefinição padrão.", "That name belongs to a built-in preset.");
    constexpr lang::Text kNotSaved = L10N("Não foi possível gravar as predefinições.", "The presets could not be saved.");

    struct Preset {
      std::string name;  // client code page; a built-in preset's is drawn from `label` instead
      const lang::Text* label;
      Settings values;
    };

    std::vector<Preset> g_presets;
    int g_builtInCount;
    bool g_loaded;

    // plugin.toml's defaults: the balanced look.
    Settings Balanced() {
      Settings s;
      s.sharpen = 0.4f;
      s.diffusion = 0.35f;
      s.motionBlur = 0.3f;
      s.vignette = 0.2f;
      s.tiltShift = 0.0f;
      s.grade = Grade::Cinematic;
      s.gradeStrength = 0.8f;
      s.weather = Weather::Off;
      s.weatherStrength = 0.8f;
      s.gray = Gray::WhenDead;
      s.shadows = 0.75f;
      s.shadowSoftness = 0.3f;
      s.water = 0.8f;
      s.smoothAnimations = true;
      s.smoothSprites = true;
      return s;
    }

    // Every effect off: the game's picture, with the strengths left where the balanced look has them.
    Settings Classic() {
      Settings s = Balanced();
      s.sharpen = s.diffusion = s.motionBlur = s.vignette = s.tiltShift = 0.0f;
      s.grade = Grade::Off;
      s.gray = Gray::Off;
      s.shadows = s.water = 0.0f;
      s.smoothAnimations = s.smoothSprites = false;
      return s;
    }

    // The cheap effects only: sharpening, smooth map animations and calm water; no post-processing blur or shadows.
    Settings Light() {
      Settings s = Classic();
      s.sharpen = 0.3f;
      s.gray = Gray::WhenDead;
      s.water = 0.5f;
      s.smoothAnimations = true;
      return s;
    }

    Settings Maximum() {
      Settings s = Balanced();
      s.sharpen = 0.5f;
      s.diffusion = 0.5f;
      s.motionBlur = 0.5f;
      s.vignette = 0.3f;
      s.gradeStrength = 1.0f;
      s.shadows = 0.85f;
      s.shadowSoftness = 0.5f;
      s.water = 1.0f;
      return s;
    }

    constexpr lang::Text kClassic = L10N("Clássico", "Classic");
    constexpr lang::Text kLight = L10N("Leve", "Light");
    constexpr lang::Text kBalanced = L10N("Equilibrado", "Balanced");
    constexpr lang::Text kMaximum = L10N("Máximo", "Maximum");

    std::wstring Wide(const std::string& text, UINT codePage) {
      if (text.empty()) return {};
      const int length = MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
      std::wstring wide(length, L'\0');
      MultiByteToWideChar(codePage, 0, text.data(), static_cast<int>(text.size()), wide.data(), length);
      return wide;
    }

    std::string Narrow(const std::wstring& text, UINT codePage) {
      if (text.empty()) return {};
      const int length = WideCharToMultiByte(codePage, 0, text.data(), static_cast<int>(text.size()), nullptr, 0, nullptr, nullptr);
      std::string narrow(length, '\0');
      WideCharToMultiByte(codePage, 0, text.data(), static_cast<int>(text.size()), narrow.data(), length, nullptr, nullptr);
      return narrow;
    }

    bool SameName(const std::string& a, const std::string& b) {
      const std::wstring wa = Wide(a, g_textCodePage), wb = Wide(b, g_textCodePage);
      return CompareStringOrdinal(wa.c_str(), static_cast<int>(wa.size()), wb.c_str(), static_cast<int>(wb.size()), TRUE) == CSTR_EQUAL;
    }

    std::string FilePath() {
      HMODULE module = nullptr;
      char path[MAX_PATH];
      if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                              reinterpret_cast<const char*>(&g_presets), &module)) {
        return {};
      }
      const DWORD length = GetModuleFileNameA(module, path, MAX_PATH);
      if (length < 4 || length >= MAX_PATH) return {};
      return std::string(path, length - 4) + "-presets.txt";  // <Name>.dll -> <Name>-presets.txt
    }

    std::string Trimmed(const std::string& text) {
      std::size_t start = 0, end = text.size();
      while (start < end && (text[start] == ' ' || text[start] == '\t' || text[start] == '\r')) ++start;
      while (end > start && (text[end - 1] == ' ' || text[end - 1] == '\t' || text[end - 1] == '\r')) --end;
      return text.substr(start, end - start);
    }

    void Load() {
      g_loaded = true;
      g_presets.push_back({{}, &kClassic, Classic()});
      g_presets.push_back({{}, &kLight, Light()});
      g_presets.push_back({{}, &kBalanced, Balanced()});
      g_presets.push_back({{}, &kMaximum, Maximum()});
      g_builtInCount = static_cast<int>(g_presets.size());

      std::FILE* file = std::fopen(FilePath().c_str(), "rb");
      if (!file) return;
      std::string text;
      char buffer[4096];
      for (std::size_t read; (read = std::fread(buffer, 1, sizeof(buffer), file)) > 0;) text.append(buffer, read);
      std::fclose(file);
      if (text.compare(0, 3, "\xEF\xBB\xBF") == 0) text.erase(0, 3);  // a byte order mark from a text editor

      Preset* current = nullptr;
      for (std::size_t start = 0; start < text.size();) {
        std::size_t end = text.find('\n', start);
        if (end == std::string::npos) end = text.size();
        const std::string line = Trimmed(text.substr(start, end - start));
        start = end + 1;
        if (line.empty() || line[0] == '#') continue;
        if (line[0] == '[' && line.back() == ']') {
          const std::string name = Narrow(Wide(Trimmed(line.substr(1, line.size() - 2)), CP_UTF8), g_textCodePage);
          current = nullptr;
          if (name.empty()) continue;
          for (int i = g_builtInCount; i < static_cast<int>(g_presets.size()); ++i) {
            if (SameName(g_presets[i].name, name)) current = &g_presets[i];
          }
          if (!current) {
            g_presets.push_back({name, nullptr, Balanced()});
            current = &g_presets.back();
          }
          continue;
        }
        const std::size_t equals = line.find('=');
        if (!current || equals == std::string::npos) continue;
        const std::string key = Trimmed(line.substr(0, equals)), value = Trimmed(line.substr(equals + 1));
        for (int i = 0; i < kSettingCount; ++i) {
          float parsed = 0.0f;
          if (key == kSettingInfo[i].key && ParseSetting(i, value.c_str(), parsed)) SetSetting(current->values, i, parsed);
        }
      }
    }

    void EnsureLoaded() {
      if (!g_loaded) Load();
    }

    bool Write() {
      std::string output = "# EnhancedGraphics presets, saved from the /graphics window. UTF-8; one [name] per preset.\n";
      for (int i = g_builtInCount; i < static_cast<int>(g_presets.size()); ++i) {
        output += "\n[" + Narrow(Wide(g_presets[i].name, g_textCodePage), CP_UTF8) + "]\n";
        for (int setting = 0; setting < kSettingCount; ++setting) {
          output += std::string(kSettingInfo[setting].key) + " = " + FormatSetting(g_presets[i].values, setting) + "\n";
        }
      }
      const std::string path = FilePath(), temporary = path + ".tmp";
      std::FILE* file = std::fopen(temporary.c_str(), "wb");
      if (!file) return false;
      const bool written = std::fwrite(output.data(), 1, output.size(), file) == output.size();
      if (std::fclose(file) != 0 || !written || !MoveFileExA(temporary.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileA(temporary.c_str());
        return false;
      }
      return true;
    }
  }

  int Count() {
    EnsureLoaded();
    return static_cast<int>(g_presets.size());
  }

  const char* Name(int index) {
    EnsureLoaded();
    const Preset& preset = g_presets[index];
    return preset.label ? lang::Get(*preset.label) : preset.name.c_str();
  }

  bool BuiltIn(int index) {
    EnsureLoaded();
    return index < g_builtInCount;
  }

  const Settings& Values(int index) {
    EnsureLoaded();
    return g_presets[index].values;
  }

  int Save(const std::string& typed, const Settings& values, const char** error) {
    EnsureLoaded();
    std::string name;
    for (char c : typed) {
      if (c != '[' && c != ']' && c != '\r' && c != '\n' && c != '\t') name += c;
    }
    name = Trimmed(name);
    if (name.empty()) {
      *error = lang::Get(kEmptyName);
      return -1;
    }
    for (int i = 0; i < g_builtInCount; ++i) {
      if (SameName(Name(i), name)) {
        *error = lang::Get(kBuiltInName);
        return -1;
      }
    }
    int index = -1;
    for (int i = g_builtInCount; i < static_cast<int>(g_presets.size()); ++i) {
      if (SameName(g_presets[i].name, name)) index = i;
    }
    if (index < 0) {
      g_presets.push_back({name, nullptr, values});
      index = static_cast<int>(g_presets.size()) - 1;
    } else {
      g_presets[index].values = values;
    }
    if (!Write()) {
      *error = lang::Get(kNotSaved);
      return -1;
    }
    return index;
  }

  bool Remove(int index) {
    EnsureLoaded();
    if (index < g_builtInCount || index >= static_cast<int>(g_presets.size())) return false;
    g_presets.erase(g_presets.begin() + index);
    return Write();
  }
}
