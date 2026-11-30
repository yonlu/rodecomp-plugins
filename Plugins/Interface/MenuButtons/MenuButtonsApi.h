// MenuButtons' API for dependent plugins (dependencies: MenuButtons = "^1.2.0"): a button of their own in the menu
// below the HP/SP bars. MenuButtons owns the menu's grid (UIMenuIconWnd::OnCreate lays every button out again), so a
// plugin's button is placed with the others, after the game's and the Extra buttons, in registration order.
#ifndef RAGEXE_PLUGIN_MENUBUTTONS_MENUBUTTONSAPI_H
#define RAGEXE_PLUGIN_MENUBUTTONS_MENUBUTTONSAPI_H

#ifdef MENUBUTTONS_EXPORTS
#define MENUBUTTONS_API __declspec(dllexport)
#else
#define MENUBUTTONS_API __declspec(dllimport)
#endif

// `bitmap` and `pressedBitmap` are textures (data/texture/<name>, 32x34, transparent where they are magenta): the
// button, and the button held down. `onClick` runs in game when the player clicks it, unless a replay is playing.
// `tooltip` is asked for the text every time the cursor rests on the button, so it may name a key the player can
// change; it may be nullptr, and may return nullptr or "" for no text. The text is copied.
//
// Call from RoPlugin_Init; the names are copied. A button whose textures the client does not have is logged once and
// left out. Returns false for a missing name or `onClick`, a full table (16 buttons), or when the menu's hooks could
// not be installed (logged).
MENUBUTTONS_API bool MenuButtons_Add(const char* bitmap, const char* pressedBitmap, void (*onClick)(), const char* (*tooltip)());

#endif
