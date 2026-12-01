# Plugin window preview

A window on the desktop that shows a plugin's game window as the client draws it, without the client. Save a source
file of the plugin and the preview is rebuilt and replaced in place, in the state it was in: the same trees, the same
planned ranks, the same description open. Made for the talent window (`TalentTree`); `--plugin` names another plugin
whose window opens with a chat command.

```sh
python tools/preview/preview.py --client <client folder> --toolchain <dir>
```

Both are remembered after the first run (`build/preview/client.txt`, `toolchain.txt`), so later it is
`python tools/preview/preview.py`. It needs what a plugin build needs: rodecomp's exe built and the plugin exe in
`build/exe` (`python scripts/build.py --toolchain <dir>` once). It does not touch `build/exe`, `build/plugins` or any
`relsig.lock`, so it can stay open next to a plugin build.

## Working with it

- Edit `Plugin.cpp`, `TalentData.cpp` or any other source or header of the plugin (or of a plugin it depends on) and
  save. About a second for the build and less than one for the new preview; the strip under the screen says
  `Building...` meanwhile. The new preview does not take the keyboard from the editor.
- A compile error is shown over the screen in red, and the last good build stays up until a save compiles.
- A bitmap changed in the plugin's own `data/` folder restarts the preview, which reads that folder before the
  client's data folder and archives: art shows without copying it to the client.
- The mouse works as in the game: hover, left and right click, double click, dragging the window by its title.
- `Enter` or `/` puts the cursor in the line under the screen: a chat line as typed in the game (`/talent priest`,
  `/talent reset`), or one of the preview's own lines:

  | Line | Does |
  | --- | --- |
  | `!job N` | the character's job becomes `N` (`CSession::SetJob`, as on a job change) |
  | `!move X Y` | rests the cursor at a place on the screen |
  | `!click X Y`, `!rclick X Y` | a left or right click there |
  | `!drag X Y X Y` | presses at the first place and lets go at the second |
  | `!wait MS` | waits |

- `Ctrl+1` to `Ctrl+4` zoom (whole pixels), `Ctrl+C` copies the screen, `Ctrl+T` keeps the preview on top of other
  windows, `F5` starts over (nothing done but the starting lines).
- The game's message box (`UIWindowMgr::Confirm`) is asked as a Windows message box.

`--run` gives the lines to start with (default: the plugin's `Command` setting), `--set Key=Value` a setting other
than its default, `--job N` and `--screen WxH` the character's job and the size of the game's screen.

A capture without a window, for a script or a comparison:

```sh
python tools/preview/preview.py --shot out.png --run "/talent priest" --run "!rclick 327 215"
```

## What it shows, and how far to trust it

The preview runs the plugin's own sources and the game's own compiled code for windows, buttons, text viewers,
tooltips, fonts (the same non-antialiased GDI text), bitmaps and archives: the objects of rodecomp's exe build listed
in `game-objects.txt`. It composes the screen as `UIWindowMgr::DrawWindows` does, with a window's surface as the
15-bit texture the game makes of it. Compared against a capture of the client (the Priest's trees with a talent's
description open), every pixel of the two windows was the same.

What is not the client:

- The basic skin, the default settings of the plugins (or `--set`), a screen of 1024x768 unless `--screen` says
  otherwise. A window that places itself by the size of the screen lands elsewhere on another size.
- Only the plugin and its dependencies run. What another installed plugin changes about the same window (fonts, window
  buttons, text hooks) is not there. Build and look in the client before calling a change done.
- The game's own Lua data is not loaded (`LuaScript::Call` fails): no key names in tooltips, no skill descriptions.
- Sample points and ranks live in the preview's memory, as in the client.

## When the plugin uses more of the game

A function or global of the game that the preview has no code for is never a build error. The first time it is
reached, the strip turns red and names it, with the callers:

```
needs game code the preview does not have: UIWindow::DrawFormattedText [?DrawFormattedText@...], called by ...
```

Then either

- add the object that defines it to `game-objects.txt` (the file of rodecomp's `Source` that has the function); or
- for a function of a part of the game a window should not start (the session, the network, a game mode), add a
  stand-in to `host/Game.cpp`, next to the ones there: a function hooked in the function's place, as a plugin hooks.

The preview is rebuilt when either file is saved, like for a plugin source.

## Files

| | |
| --- | --- |
| `preview.py` | builds and watches: compiles the plugins and the host, links them with the game's objects, generates a stand-in for every other name they reference, starts the preview and replaces it after each build |
| `game-objects.txt` | the game's objects in the preview |
| `host/Main.cpp` | the preview's window: screen, mouse, the line for chat commands, the record of what was done |
| `host/Game.cpp` | the state the game is in when a window opens, the stand-ins, input and drawing of a frame |
| `host/PluginHost.cpp` | the plugin host's API for the plugins in the preview (hook chains, settings, log) |
| `host/Log.cpp` | log, crash and missing-code reports, symbols |

Everything it writes is in `build/preview/` (never committed): the executable, its objects, `preview.log`, the record
of the session, and `cache/`, the files read from the client's archives, kept so that a start does not open the
archives again.
