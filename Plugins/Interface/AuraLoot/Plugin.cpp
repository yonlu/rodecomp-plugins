// The aura loot window's button in the menu below the HP/SP bars.
//
// The aura loot window is the game's own in Projeto Yufa's client (rodecomp/Source/Yufa/AuraLoot/AuraLootWnd.h): it
// also opens with the /auraloot chat command. What is left to a plugin is the menu's button, because MenuButtons owns
// that menu's grid: this plugin hands MenuButtons the button, with two functions of the exe, auraloot::ToggleWindow
// for a click and auraloot::MenuTooltip for the text under the cursor.
//
// The button's textures are data/texture/auraloot/menu.bmp and menu_press.bmp (made by make_menu_icons.py), 32x34 in
// the shape of the game's menu icons. The plugin manager installs the DLL only, so they are copied into the client's
// data folder or packed in a GRF by hand.
//
// No hooks. An exe without the aura loot window does not export the two functions, and the host then refuses to load
// this plugin (built for a different Ragexe.exe).
#include "RoPlugin.h"

#include "MenuButtonsApi.h"

#include "Yufa/AuraLoot/AuraLootWnd.h"

namespace {
  constexpr const char* kName = "AuraLoot";
  constexpr const char* kMenuBitmap = "auraloot\\menu.bmp";
  constexpr const char* kMenuPressedBitmap = "auraloot\\menu_press.bmp";
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  if (!MenuButtons_Add(kMenuBitmap, kMenuPressedBitmap, &auraloot::ToggleWindow, &auraloot::MenuTooltip)) {
    host->Log("%s: MenuButtons did not take the menu button, the aura loot window opens with its chat command only", kName);
    return false;
  }
  host->Log("%s: the aura loot window has a button in the menu", kName);
  return true;
}
