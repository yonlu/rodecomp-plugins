// The player's settings: read from plugins\EnhancedGraphics.toml in RoPlugin_Init, then changed live in the game's
// settings window (Section.h), which writes them back to that file. Every module reads g_settings each frame: the player's chosen
// values (g_chosen) while enhanced graphics are on, the game's own picture (a default Settings) while they are off.
#ifndef RAGEXE_PLUGIN_ENHANCEDGRAPHICS_SETTINGS_H
#define RAGEXE_PLUGIN_ENHANCEDGRAPHICS_SETTINGS_H

#include "Yufa/Talent/TalentLang.h"

#include <string>

struct RoHostApi;

namespace enhanced {
  constexpr const char* kName = "EnhancedGraphics";
  // [settings.Enhanced]: the switch between the classic and the enhanced picture (not one of kSettingInfo).
  constexpr const char* kEnhancedKey = "Enhanced";

  enum class Grade { Off, Cinematic, Vivid, Warm, Cold, Noir, Vintage };
  enum class Weather { Off, Sunny, Sunrise, Sunset, Overcast, Fog, Rain, Snow, Night, Moonlight };
  enum class Gray { Off, Always, WhenDead };

  struct Settings {
    // Post-processing.
    float sharpen = 0.0f;
    float diffusion = 0.0f;
    float motionBlur = 0.0f;
    float vignette = 0.0f;
    float tiltShift = 0.0f;
    Grade grade = Grade::Off;
    float gradeStrength = 1.0f;
    Weather weather = Weather::Off;
    float weatherStrength = 1.0f;
    Gray gray = Gray::Off;
    // World.
    float shadows = 0.0f;         // opacity of the real-time shadows; 0 keeps the game's picture
    float shadowSoftness = 1.0f;  // penumbra scale
    float water = 0.0f;
    bool smoothAnimations = false;
    bool smoothSprites = false;

    bool PostProcessing() const;
    // The bloom passes are needed: light diffusion, or the light shafts of a weather with a low sun.
    bool Bloom() const;
  };

  // The settings as a list, in plugin.toml order: what the settings window shows and the settings file stores.
  enum class Kind { Amount, Choice, Toggle };
  struct SettingInfo {
    const char* key;            // [settings.<key>] in plugin.toml
    talents::lang::Text label;  // in the settings window, in the client's language (Yufa's talents::lang)
    Kind kind;
    float max;                  // Amount: 0..max in `step`s
    float step;
    const char* const* names;   // Choice: the stored names
    int count;
    const talents::lang::Text* choices;  // Choice: what the settings window shows for each name
  };
  constexpr int kSettingCount = 15;
  extern const SettingInfo kSettingInfo[kSettingCount];
  // An Amount's value, a Choice's index, or a Toggle's 0 / 1.
  float GetSetting(const Settings& settings, int index);
  void SetSetting(Settings& settings, int index, float value);

  // What the modules draw with. Changed only through ApplyChosen.
  extern Settings g_settings;
  // The player's values, edited in the settings window and stored in the settings file.
  extern Settings g_chosen;
  // The Enhanced setting: false draws the game's classic picture whatever g_chosen holds.
  extern bool g_enhanced;
  // Puts g_chosen (or the classic picture) into g_settings and bumps g_settingsRevision.
  void ApplyChosen();
  extern const RoHostApi* g_host;
  // Grows each time g_settings changes after start: resources built from the settings (the colour transforms, the
  // bloom targets) are rebuilt when they were built for another revision.
  extern unsigned g_settingsRevision;

  void ReadSettings(const RoHostApi* host);
  // One line describing what is on, for RoPluginHost.log.
  void LogSettings();

  // SettingsFile.cpp: plugins\EnhancedGraphics.toml, next to this DLL.
  // Fills `settings` with each setting's `default`; false when the file cannot be read.
  bool DefaultSettings(Settings& settings);
  // The Enhanced switch as the file holds it (`value`, else `default`); true when the file has no such table.
  bool ReadEnhanced();
  // A setting as a settings line writes it (0.40, true, "Cinematic"), and back; false when `text` is not one.
  std::string FormatSetting(const Settings& settings, int index);
  bool ParseSetting(int index, const char* text, float& value);
  // Stores g_chosen and g_enhanced as the file's `value` lines, as the plugin manager does; false when it cannot be written.
  bool SaveSettings();
}

#endif
