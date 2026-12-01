// The talent window's button in the menu below the HP/SP bars.
//
// The talent window is the game's own in Projeto Yufa's client (rodecomp/Source/Yufa/Talent): its trees come from
// the talent file (data\LuaFiles514\Lua Files\TalentInfo\TalentInfo.lua), its key and its chat command are the
// game's. What is left to a plugin is the menu's button, because MenuButtons owns that menu's grid
// (UIMenuIconWnd::OnCreate lays every button out again): this plugin hands MenuButtons the button, with two functions
// of the exe, talents::ToggleWindow for a click and talents::MenuTooltip for the text under the cursor.
//
// The button's textures are data/texture/talenttree/menu.bmp and menu_press.bmp, 32x34 in the shape of the game's
// menu icons. They, the trees' textures and the talent file are in this plugin's data folder: the plugin manager
// installs the DLL only, so they are copied into the client's data folder or packed in a GRF by hand.
//
// No hooks. An exe without the talent window does not export the two functions, and the host then refuses to load
// this plugin (built for a different Ragexe.exe).
#include "RoPlugin.h"

#include "MenuButtonsApi.h"

#include "Yufa/Talent/TalentWnd.h"

namespace {
  constexpr const char* kName = "TalentTree";
  constexpr const char* kMenuBitmap = "talenttree\\menu.bmp";
  constexpr const char* kMenuPressedBitmap = "talenttree\\menu_press.bmp";
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  if (!MenuButtons_Add(kMenuBitmap, kMenuPressedBitmap, &talents::ToggleWindow, &talents::MenuTooltip)) {
    host->Log("%s: MenuButtons did not take the menu button, the talent window opens with its key and its chat command only", kName);
    return false;
  }
  host->Log("%s: the talent window has a button in the menu", kName);
  return true;
}
