#include "Translate.h"

#include <windows.h>

#include <cstddef>
#include <deque>
#include <mutex>
#include <unordered_map>
#include <utility>
#include <vector>

namespace translate {
  namespace {
    constexpr unsigned kKorean = 949;

    struct Entry {
      std::string korean;
      std::string translation;          // UTF-8; empty: shown as Korean
      std::vector<std::string> pieces;  // a pattern's literal parts, one more than its values; empty for a plain text
      std::vector<bool> numeric;        // a pattern's values: a number (%d) or any text (%s)
      // The translation per code page asked for. Entries are only appended, so a text handed out stays valid.
      std::deque<std::pair<unsigned, std::string>> converted;
    };

    std::mutex g_mutex;
    std::deque<Entry> g_entries;  // a deque: the keys below point into its elements
    std::unordered_map<std::string_view, Entry*> g_plain;
    std::vector<Entry*> g_patterns;
    std::size_t g_shortest = static_cast<std::size_t>(-1);  // no text shorter than this is in the table

    // Splits a printf format into its literal parts and the kind of each value. False when `format` has no
    // conversion, or one this table does not know: it is then a plain text.
    bool Split(std::string_view format, std::vector<std::string>& pieces, std::vector<bool>& numeric) {
      pieces.assign(1, std::string());
      numeric.clear();
      for (std::size_t i = 0; i < format.size(); ++i) {
        if (format[i] != '%') {
          pieces.back() += format[i];
          continue;
        }
        if (i + 1 < format.size() && format[i + 1] == '%') {
          pieces.back() += '%';
          ++i;
          continue;
        }
        std::size_t end = format.find_first_not_of("-+ #0123456789.lhI", i + 1);
        if (end == std::string_view::npos) {
          return false;
        }
        const char conversion = format[end];
        if (conversion != 'd' && conversion != 'i' && conversion != 'u' && conversion != 's') {
          return false;
        }
        numeric.push_back(conversion != 's');
        pieces.emplace_back();
        i = end;
      }
      return !numeric.empty();
    }

    bool IsNumber(std::string_view value) {
      return !value.empty() && value.find_first_not_of("0123456789-,.") == std::string_view::npos;
    }

    // The values `text` has where the pattern has conversions; each is the shortest that lets the rest match.
    bool Match(const Entry& pattern, std::string_view text, std::vector<std::string_view>& values) {
      const std::vector<std::string>& pieces = pattern.pieces;
      const std::string& first = pieces.front();
      const std::string& last = pieces.back();
      if (text.size() < first.size() + last.size() || text.compare(0, first.size(), first) != 0 ||
          text.compare(text.size() - last.size(), last.size(), last) != 0) {
        return false;
      }
      const std::size_t end = text.size() - last.size();
      const std::size_t count = pieces.size() - 1;
      std::size_t position = first.size();
      values.clear();
      for (std::size_t i = 0; i < count; ++i) {
        std::size_t stop = end;
        std::size_t next = end;
        if (i + 1 < count) {
          const std::string& separator = pieces[i + 1];
          stop = text.find(separator, position);
          if (stop == std::string_view::npos || stop + separator.size() > end) {
            return false;
          }
          next = stop + separator.size();
        }
        const std::string_view value = text.substr(position, stop - position);
        if (pattern.numeric[i] && !IsNumber(value)) {
          return false;
        }
        values.push_back(value);
        position = next;
      }
      return true;
    }

    const std::string& Converted(Entry& entry, unsigned codePage) {
      for (const auto& [page, text] : entry.converted) {
        if (page == codePage) {
          return text;
        }
      }
      return entry.converted.emplace_back(codePage, Convert(entry.translation, CP_UTF8, codePage)).second;
    }

    // `form` with %1 to %9 replaced by the values, a value that is a text of the table by its translation.
    void Fill(std::string_view form, const std::vector<std::string_view>& values, unsigned codePage, std::string& text) {
      text.clear();
      for (std::size_t i = 0; i < form.size(); ++i) {
        if (form[i] != '%' || i + 1 == form.size()) {
          text += form[i];
          continue;
        }
        const char next = form[++i];
        const std::size_t index = static_cast<std::size_t>(next - '1');
        if (next < '1' || next > '9' || index >= values.size()) {
          text += next == '%' ? std::string_view("%") : form.substr(i - 1, 2);
          continue;
        }
        const auto found = g_plain.find(values[index]);
        if (found != g_plain.end() && !found->second->translation.empty()) {
          text += Converted(*found->second, codePage);
        } else {
          text += values[index];
        }
      }
    }
  }

  std::string Convert(std::string_view text, unsigned from, unsigned to) {
    if (text.empty()) {
      return {};
    }
    const int size = static_cast<int>(text.size());
    std::wstring wide(static_cast<std::size_t>(MultiByteToWideChar(from, 0, text.data(), size, nullptr, 0)), L'\0');
    MultiByteToWideChar(from, 0, text.data(), size, wide.data(), static_cast<int>(wide.size()));
    const int wideSize = static_cast<int>(wide.size());
    std::string converted(static_cast<std::size_t>(WideCharToMultiByte(to, 0, wide.data(), wideSize, nullptr, 0, nullptr, nullptr)), '\0');
    WideCharToMultiByte(to, 0, wide.data(), wideSize, converted.data(), static_cast<int>(converted.size()), nullptr, nullptr);
    return converted;
  }

  bool Add(std::string_view korean, std::string_view translation) {
    std::lock_guard lock(g_mutex);
    for (Entry& entry : g_entries) {
      if (entry.korean == korean) {
        entry.translation = translation;
        entry.converted.clear();
        return true;
      }
    }
    Entry entry;
    entry.korean = korean;
    entry.translation = translation;
    std::size_t shortest = korean.size();
    if (Split(korean, entry.pieces, entry.numeric)) {
      shortest = 0;
      for (std::size_t i = 0; i < entry.pieces.size(); ++i) {
        if (i != 0 && i + 1 != entry.pieces.size() && entry.pieces[i].empty()) {
          return false;
        }
        shortest += entry.pieces[i].size();
      }
    } else {
      entry.pieces.clear();
      entry.numeric.clear();
    }
    Entry& added = g_entries.emplace_back(std::move(entry));
    if (added.pieces.empty()) {
      g_plain.emplace(added.korean, &added);
    } else {
      g_patterns.push_back(&added);
    }
    if (shortest < g_shortest) {
      g_shortest = shortest;
    }
    return true;
  }

  Kind Find(std::string_view text, unsigned codePage, std::string_view& translation) {
    if (text.size() < g_shortest) {
      return Kind::None;
    }
    static thread_local std::vector<std::string_view> values;
    static thread_local std::string filled;
    std::lock_guard lock(g_mutex);
    Entry* entry = nullptr;
    if (const auto found = g_plain.find(text); found != g_plain.end()) {
      entry = found->second;
    } else {
      for (Entry* pattern : g_patterns) {
        if (Match(*pattern, text, values)) {
          entry = pattern;
          break;
        }
      }
    }
    if (entry == nullptr) {
      return Kind::None;
    }
    if (entry->translation.empty()) {
      return codePage == kKorean ? Kind::None : Kind::Korean;
    }
    const std::string& converted = Converted(*entry, codePage);
    if (entry->pieces.empty()) {
      translation = converted;
    } else {
      Fill(converted, values, codePage, filled);
      translation = filled;
    }
    return Kind::Text;
  }
}
