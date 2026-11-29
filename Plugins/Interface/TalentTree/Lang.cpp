#include "Lang.h"

#include "Network/TextEncoding.h"

#include <windows.h>

#include <map>
#include <string>
#include <utility>

namespace lang {
  namespace {
    Language g_language = kPortuguese;

    std::string Convert(const char8_t* utf8, UINT codePage) {
      const char* source = reinterpret_cast<const char*>(utf8);
      const int wideLength = MultiByteToWideChar(CP_UTF8, 0, source, -1, nullptr, 0);
      std::wstring wide(wideLength > 0 ? wideLength : 1, L'\0');
      MultiByteToWideChar(CP_UTF8, 0, source, -1, wide.data(), wideLength);
      int length = WideCharToMultiByte(codePage, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
      if (length <= 0) {
        codePage = CP_ACP;
        length = WideCharToMultiByte(codePage, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
      }
      std::string text(length > 0 ? length : 1, '\0');
      WideCharToMultiByte(codePage, 0, wide.c_str(), -1, text.data(), length, nullptr, nullptr);
      text.resize(std::strlen(text.c_str()));
      return text;
    }
  }

  void Select(Language language) {
    g_language = language;
  }

  const char* Get(const Text& text) {
    // The code page is part of the key: the client sets it while it starts, from clientinfo.xml's langtype.
    static std::map<std::pair<const char8_t*, UINT>, std::string> converted;
    const char8_t* source = text.in[g_language];
    const auto key = std::make_pair(source, g_textCodePage);
    auto entry = converted.find(key);
    if (entry == converted.end()) {
      entry = converted.emplace(key, Convert(source, g_textCodePage)).first;
    }
    return entry->second.c_str();
  }
}
