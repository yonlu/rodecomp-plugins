// Shared helpers for PlaytestBridge: CP1252 <-> UTF-8 conversion and readable enum names.
#ifndef RAGEXE_PLUGIN_PLAYTESTBRIDGE_BRIDGECOMMON_H
#define RAGEXE_PLUGIN_PLAYTESTBRIDGE_BRIDGECOMMON_H

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <windows.h>

namespace playtest {
  constexpr const char* kName = "PlaytestBridge";

  inline std::string Cp1252ToUtf8(const char* text, std::size_t length) {
    if (!text || length == 0) {
      return {};
    }
    const int wideLen = MultiByteToWideChar(1252, 0, text, static_cast<int>(length), nullptr, 0);
    if (wideLen <= 0) {
      return {};
    }
    std::wstring wide(static_cast<std::size_t>(wideLen), L'\0');
    MultiByteToWideChar(1252, 0, text, static_cast<int>(length), wide.data(), wideLen);
    const int utf8Len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLen, nullptr, 0, nullptr, nullptr);
    if (utf8Len <= 0) {
      return {};
    }
    std::string utf8(static_cast<std::size_t>(utf8Len), '\0');
    WideCharToMultiByte(CP_UTF8, 0, wide.data(), wideLen, utf8.data(), utf8Len, nullptr, nullptr);
    return utf8;
  }

  inline std::string Cp1252ToUtf8(const char* text) {
    if (!text) {
      return {};
    }
    return Cp1252ToUtf8(text, std::strlen(text));
  }

  inline std::string Cp1252ToUtf8(const std::string& text) {
    return Cp1252ToUtf8(text.data(), text.size());
  }

  inline std::string SafeFixedCp1252ToUtf8(const char* buf, std::size_t maxLen) {
    if (!buf || maxLen == 0) {
      return {};
    }
    std::size_t len = 0;
    while (len < maxLen && buf[len] != '\0') {
      ++len;
    }
    return Cp1252ToUtf8(buf, len);
  }

  inline std::string Utf8ToCp1252(const std::string& text) {
    if (text.empty()) {
      return {};
    }
    const int wideLen = MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), nullptr, 0);
    if (wideLen <= 0) {
      return text;
    }
    std::wstring wide(static_cast<std::size_t>(wideLen), L'\0');
    MultiByteToWideChar(CP_UTF8, 0, text.data(), static_cast<int>(text.size()), wide.data(), wideLen);
    const int mbLen = WideCharToMultiByte(1252, 0, wide.data(), wideLen, nullptr, 0, nullptr, nullptr);
    if (mbLen <= 0) {
      return text;
    }
    std::string out(static_cast<std::size_t>(mbLen), '\0');
    WideCharToMultiByte(1252, 0, wide.data(), wideLen, out.data(), mbLen, nullptr, nullptr);
    return out;
  }

  inline std::string StripColorTags(const std::string& text) {
    std::string out;
    out.reserve(text.size());
    for (std::size_t i = 0; i < text.size(); ++i) {
      if (text[i] == '^' && i + 6 < text.size()) {
        bool hex = true;
        for (std::size_t k = 1; k <= 6; ++k) {
          const unsigned char c = static_cast<unsigned char>(text[i + k]);
          const bool ok = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
          if (!ok) {
            hex = false;
            break;
          }
        }
        if (hex) {
          i += 6;
          continue;
        }
      }
      out.push_back(text[i]);
    }
    return out;
  }

  inline const char* LoginStateName(int state) {
    switch (state) {
      case 0: return "warning";
      case 1: return "license";
      case 2: return "select_account";
      case 3: return "login";
      case 4: return "connect_account";
      case 5: return "connect_char";
      case 6: return "select_server";
      case 7: return "select_character";
      case 8: return "create_character";
      case 9: return "request_select_character";
      case 10: return "request_create_character";
      case 11: return "request_delete_character";
      case 12: return "connect_zone";
      case 13: return "reset_login";
      case 19: return "select_union_character";
      case 24: return "mobile_otp";
      case 30: return "select_map";
      case 38: return "connect_agency";
      default: return "other";
    }
  }

  inline const char* ActorTypeName(unsigned char objectType) {
    switch (objectType) {
      case 0: return "pc";
      case 1: return "npc";
      case 5: return "mob";
      case 6: return "npc_evt";
      case 8: return "homunculus";
      case 9: return "mercenary";
      case 10: return "elemental";
      case 12: return "disguised";
      case 13: return "abr";
      case 14: return "bionic";
      default: return "other";
    }
  }

  inline const char* WindowIdName(int id) {
    switch (id) {
      case 0: return "basic_info";
      case 1: return "chat";
      case 2: return "select_server";
      case 3: return "login";
      case 4: return "make_char";
      case 6: return "wait";
      case 7: return "loading";
      case 8: return "inventory";
      case 9: return "tooltip";
      case 10: return "equip";
      case 11: return "status";
      case 13: return "option";
      case 14: return "minimap_zoom";
      case 15: return "item_drop_cnt";
      case 16: return "say_dialog";
      case 17: return "choose_menu";
      case 18: return "context_menu";
      case 19: return "restart";
      case 20: return "notice_confirm";
      case 21: return "notify_levelup";
      case 22: return "item_shop";
      case 23: return "item_purchase";
      case 24: return "item_sell";
      case 25: return "choose_sell_buy";
      case 33: return "storage";
      case 34: return "party_friends";
      case 36: return "shortcut";
      case 37: return "skill_list";
      case 38: return "tip_of_the_day";
      case 48: return "quit";
      case 56: return "npc_num_input";
      case 59: return "guild";
      case 78: return "illust";
      case 100: return "npc_text_input";
      case 129: return "rebirth";
      case 140: return "world_map";
      case 155: return "esc_option";
      case 156: return "hotkey";
      case 203: return "navigation";
      case 204: return "quest_display";
      case 226: return "say_dialog_overlay";
      case 273: return "minimap";
      case 277: return "select_char";
      case 278: return "new_make_char";
      case 307: return "menu_icons";
      case 315: return "tipbox";
      case 318: return "cash_shop";
      case 321: return "quest";
      case 10014: return "game_settings";
      default: return "";
    }
  }
}

#endif
