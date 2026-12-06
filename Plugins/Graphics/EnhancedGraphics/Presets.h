// Presets of the plugin's settings (Section.h): a few built-in looks, then the ones the player saved under a name of their own.
// The player's presets live in plugins\EnhancedGraphics-presets.txt, next to the settings file, in UTF-8 so the file
// can be edited by hand:
//   [My preset]
//   Sharpen = 0.40
//   Grade = "Cinematic"
//   ...
// with the settings file's keys and value forms. A key a preset leaves out keeps its built-in balanced value.
#ifndef RAGEXE_PLUGIN_ENHANCEDGRAPHICS_PRESETS_H
#define RAGEXE_PLUGIN_ENHANCEDGRAPHICS_PRESETS_H

#include "Settings.h"

#include <string>

namespace enhanced::presets {
  // Built-in presets first, then the player's, in the order they were saved. Reads the file the first time.
  int Count();
  // The name in the client's code page, as the settings window draws it.
  const char* Name(int index);
  bool BuiltIn(int index);
  const Settings& Values(int index);

  // Stores `values` under `name` (in the client's code page), replacing a player's preset of the same name, and
  // writes the file. Returns the preset's index, or -1: an empty name, a built-in preset's name, or a write error
  // (`error` says which, in the client's language).
  int Save(const std::string& name, const Settings& values, const char** error);
  // Deletes a player's preset and writes the file; false for a built-in one or a write error.
  bool Remove(int index);
}

#endif
