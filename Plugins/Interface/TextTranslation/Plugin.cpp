// The game's built-in Korean texts, translated where they are drawn.
// The exe holds a few hundred Korean string literals that never pass through msgstringtable: "메시지", the caption 371
// calls of UIWindowMgr::Confirm give their message box, the tabs of the equipment properties window, the lines of a pet
// egg's description, and more. Their bytes are code page 949, and TextContext decodes what it draws with the code page of the
// service type's font (1252 on Brazil), so every language but Korean shows them as Latin mojibake ("¸Þ½ÃÁö"). Several
// are obfuscated in the exe and decoded at run time, so the text can only be recognised when it is drawn.
// All of the game's text becomes Unicode in two functions, the only callers of GetTextExtentPoint32W and TextOutW
// outside the DX7 presentation code:
// - TextContext::MeasurePart is hooked so a translated text is measured as it will be drawn (centred titles, fitted
//   labels);
// - TextContext::DrawPart is hooked to draw it.
// Both look the bytes up in the table of Translate.cpp, by exact text or by pattern, never by guessing that a text
// "looks Korean": in upper-case Portuguese "AÇÃO" holds C7 C3, a valid Hangul byte pair.
// - Language: which column of Texts.cpp fills the table. Korean leaves every translation empty: the text is then
//   measured and drawn with HANGUL_CHARSET, which decodes it with code page 949 and makes FontCache create a Korean
//   font (as KoreanText does for the map-name banner).
// - File: more texts, read into the same table after the built-in ones, so a line replaces a built-in translation.
// - LogUntranslated: DrawPart also logs, once each, the texts that are not in the table and are made of KS X 1001
//   pairs only. Here a guess is harmless: it only writes a line.
// Not reached: a text the game cuts or wraps before drawing arrives in pieces that match nothing, and the texts of
// Windows message boxes never come here.
#include "RoPlugin.h"

#include "Texts.h"
#include "Translate.h"

#include "Render/Text/TextContext.h"

#include <windows.h>

#include <cstddef>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <unordered_set>

namespace {
  constexpr const char* kName = "TextTranslation";
  constexpr unsigned kKoreanCodePage = 949;
  constexpr std::size_t kMaxLogged = 2000;

  const RoHostApi* g_host;
  bool g_logUntranslated;

  SIZE (TextContext::*g_measurePart)(const char*, int, unsigned);
  void (TextContext::*g_drawPart)(int, int, const char*, int, unsigned);

  // Hangul: at least one Hangul syllable pair (lead B0-C8), and every non-ASCII byte in a KS X 1001 pair from the
  // symbol rows (lead A1-AC) or the syllable rows, trail A1-FE. The same test as KoreanText's.
  bool LooksKorean(std::string_view text) {
    bool hangul = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
      const auto lead = static_cast<unsigned char>(text[i]);
      if (lead < 0x80) {
        continue;
      }
      if (i + 1 >= text.size()) {
        return false;
      }
      const auto trail = static_cast<unsigned char>(text[i + 1]);
      const bool syllable = lead >= 0xB0 && lead <= 0xC8;
      if (!(syllable || (lead >= 0xA1 && lead <= 0xAC)) || trail < 0xA1 || trail > 0xFE) {
        return false;
      }
      hangul = hangul || syllable;
      ++i;
    }
    return hangul;
  }

  // `text` between quotes as the translations file spells it.
  std::string Quoted(std::string_view text) {
    std::string quoted = "\"";
    for (const char letter : text) {
      if (letter == '"' || letter == '\\') {
        quoted += '\\';
      }
      if (letter == '\n') {
        quoted += "\\n";
      } else {
        quoted += letter;
      }
    }
    return quoted + '"';
  }

  void LogUntranslated(std::string_view text) {
    static std::mutex mutex;
    static std::unordered_set<std::string> logged;
    if (!LooksKorean(text)) {
      return;
    }
    {
      std::lock_guard lock(mutex);
      if (logged.size() >= kMaxLogged || !logged.emplace(text).second) {
        return;
      }
    }
    g_host->Log("%s: no translation: %s = \"\"", kName, Quoted(translate::Convert(text, kKoreanCodePage, CP_UTF8)).c_str());
  }

  struct ContextHook : TextContext {
    SIZE MeasurePart(const char* text, int bytes, unsigned charset) {
      if (text != nullptr && bytes > 0) {
        std::string_view translation;
        switch (translate::Find({text, static_cast<std::size_t>(bytes)}, CodePage(charset), translation)) {
        case translate::Kind::Text:
          return (this->*g_measurePart)(translation.data(), static_cast<int>(translation.size()), charset);
        case translate::Kind::Korean:
          return (this->*g_measurePart)(text, bytes, HANGUL_CHARSET);
        case translate::Kind::None:
          break;
        }
      }
      return (this->*g_measurePart)(text, bytes, charset);
    }

    // The original decodes with m_charset and takes only the font from `charset`.
    void DrawPart(int x, int y, const char* text, int bytes, unsigned charset) {
      if (text != nullptr && bytes > 0) {
        const std::string_view original(text, static_cast<std::size_t>(bytes));
        const unsigned codePage = CodePage(this->m_charset);
        std::string_view translation;
        switch (translate::Find(original, codePage, translation)) {
        case translate::Kind::Text:
          (this->*g_drawPart)(x, y, translation.data(), static_cast<int>(translation.size()), charset);
          return;
        case translate::Kind::Korean: {
          const unsigned previous = this->m_charset;
          this->m_charset = HANGUL_CHARSET;
          (this->*g_drawPart)(x, y, text, bytes, HANGUL_CHARSET);
          this->m_charset = previous;
          return;
        }
        case translate::Kind::None:
          if (g_logUntranslated && codePage != kKoreanCodePage) {
            LogUntranslated(original);
          }
          break;
        }
      }
      (this->*g_drawPart)(x, y, text, bytes, charset);
    }
  };

  // Reads one "..." of `line` from `position` (at the opening quote) into `text`, leaving `position` after the
  // closing quote. \" \\ and \n are the escapes.
  bool ReadQuoted(std::string_view line, std::size_t& position, std::string& text) {
    text.clear();
    if (position >= line.size() || line[position] != '"') {
      return false;
    }
    for (++position; position < line.size(); ++position) {
      char letter = line[position];
      if (letter == '"') {
        ++position;
        return true;
      }
      if (letter == '\\' && position + 1 < line.size()) {
        letter = line[++position];
        if (letter == 'n') {
          letter = '\n';
        }
      }
      text += letter;
    }
    return false;
  }

  std::size_t SkipSpaces(std::string_view line, std::size_t position) {
    position = line.find_first_not_of(" \t\r", position);
    return position == std::string_view::npos ? line.size() : position;
  }

  // The translations file: UTF-8, one `"Korean text" = "translation"` per line, # for a comment. Returns the number
  // of texts read, -1 when the file cannot be read.
  int LoadFile(const char* path) {
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
      return -1;
    }
    const DWORD size = GetFileSize(file, nullptr);
    std::string content(size == INVALID_FILE_SIZE ? 0 : size, '\0');
    DWORD read = 0;
    const bool ok = size != INVALID_FILE_SIZE && ReadFile(file, content.data(), static_cast<DWORD>(content.size()), &read, nullptr) != FALSE;
    CloseHandle(file);
    if (!ok) {
      return -1;
    }
    content.resize(read);

    std::string_view rest = content;
    if (rest.substr(0, 3) == "\xEF\xBB\xBF") {
      rest.remove_prefix(3);
    }
    int count = 0;
    int refused = 0;
    std::string korean;
    std::string translation;
    for (int number = 1; !rest.empty(); ++number) {
      const std::size_t end = rest.find('\n');
      const std::string_view line = rest.substr(0, end);
      rest.remove_prefix(end == std::string_view::npos ? rest.size() : end + 1);

      std::size_t position = SkipSpaces(line, 0);
      if (position == line.size() || line[position] == '#') {
        continue;
      }
      bool valid = ReadQuoted(line, position, korean) && !korean.empty();
      position = SkipSpaces(line, position);
      valid = valid && position < line.size() && line[position] == '=';
      position = SkipSpaces(line, position + 1);
      valid = valid && ReadQuoted(line, position, translation) && SkipSpaces(line, position) == line.size();
      if (valid && translate::Add(translate::Convert(korean, CP_UTF8, kKoreanCodePage), translation)) {
        ++count;
      } else if (++refused <= 5) {
        g_host->Log("%s: %s line %d left out: expected \"Korean text\" = \"translation\"", kName, path, number);
      }
    }
    if (refused > 5) {
      g_host->Log("%s: %s: %d more lines left out", kName, path, refused - 5);
    }
    return count;
  }
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  g_host = host;
  if (host->version < 6) {
    host->Log("%s: needs RoPluginHost API 6 for settings, found %u", kName, host->version);
    return false;
  }

  const char* language = host->SettingString(kName, "Language");
  const bool korean = std::strcmp(language, "Korean") == 0;
  const texts::Language column = std::strcmp(language, "English") == 0 ? texts::kEnglish : texts::kPortuguese;
  for (int i = 0; i < texts::kBuiltInCount; ++i) {
    const texts::BuiltIn& text = texts::kBuiltIn[i];
    if (!translate::Add(text.korean, korean ? "" : reinterpret_cast<const char*>(text.in[column]))) {
      host->Log("%s: built-in text %d left out: two values with nothing between them", kName, i);
    }
  }

  const char* file = host->SettingString(kName, "File");
  const int fromFile = *file ? LoadFile(file) : 0;
  if (fromFile < 0) {
    host->Log("%s: cannot read %s, only the built-in texts are translated", kName, file);
  }
  g_logUntranslated = host->SettingBool(kName, "LogUntranslated");

  if (!ro::Hook(host, &TextContext::MeasurePart, &ContextHook::MeasurePart, g_measurePart, kName) ||
      !ro::Hook(host, &TextContext::DrawPart, &ContextHook::DrawPart, g_drawPart, kName)) {
    return false;
  }
  host->Log("%s: %d built-in Korean texts shown in %s, %d more from the translations file%s", kName, texts::kBuiltInCount, language,
            fromFile < 0 ? 0 : fromFile, g_logUntranslated ? "; texts with no translation are logged" : "");
  return true;
}
