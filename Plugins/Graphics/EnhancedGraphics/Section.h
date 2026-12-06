// The plugin's section of the game's settings window: every setting of the plugin, its presets and the switch back
// to the classic picture, under Gráficos. /graphics in the chat opens the window there. A change applies at once and
// is saved to plugins\EnhancedGraphics.toml.
#ifndef RAGEXE_PLUGIN_ENHANCEDGRAPHICS_SECTION_H
#define RAGEXE_PLUGIN_ENHANCEDGRAPHICS_SECTION_H

struct RoHostApi;

namespace enhanced {
  // settingswnd::RegisterWindow (hooked): adds the section; CSession::GetTalkType (hooked): recognises /graphics.
  bool InstallSection(const RoHostApi* host);
}

#endif
