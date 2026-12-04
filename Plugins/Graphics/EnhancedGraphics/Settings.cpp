#include "Settings.h"

#include "RoPlugin.h"

#include <algorithm>
#include <cstring>

// A text in Portuguese and English, as Yufa's windows write theirs (talents::lang picks one when drawn).
#define L10N(portuguese, english) {{u8##portuguese, u8##english}}

namespace enhanced {
  Settings g_settings;
  Settings g_chosen;
  bool g_enhanced = true;
  const RoHostApi* g_host;
  unsigned g_settingsRevision;

  namespace {
    const char* const kGrades[] = {"Off", "Cinematic", "Vivid", "Warm", "Cold", "Noir", "Vintage"};
    const char* const kWeathers[] = {"Off", "Sunny", "Sunrise", "Sunset", "Overcast", "Fog", "Rain", "Snow", "Night", "Moonlight"};
    const char* const kGrays[] = {"Off", "Always", "WhenDead"};

    const talents::lang::Text kGradeLabels[] = {
      L10N("Desligado", "Off"), L10N("Cinematográfico", "Cinematic"), L10N("Vívido", "Vivid"), L10N("Quente", "Warm"),
      L10N("Frio", "Cold"),      L10N("Noir", "Noir"),                 L10N("Vintage", "Vintage"),
    };
    const talents::lang::Text kWeatherLabels[] = {
      L10N("Desligado", "Off"),     L10N("Ensolarado", "Sunshine"), L10N("Nascer do sol", "Sunrise"), L10N("Pôr do sol", "Sunset"),
      L10N("Nublado", "Overcast"),  L10N("Neblina", "Fog"),         L10N("Chuva", "Rain"),            L10N("Neve", "Snow"),
      L10N("Noite", "Night"),       L10N("Luar", "Moonlight"),
    };
    const talents::lang::Text kGrayLabels[] = {L10N("Desligado", "Off"), L10N("Sempre", "Always"), L10N("Ao morrer", "When dead")};

    enum Index { kGrade = 5, kWeather = 7, kGray = 9, kSmoothAnimations = 13, kSmoothSprites = 14 };

    // The Amount settings' fields, by index.
    float Settings::* const kAmounts[kSettingCount] = {
      &Settings::sharpen,  &Settings::diffusion,     &Settings::motionBlur, &Settings::vignette,        &Settings::tiltShift,
      nullptr,             &Settings::gradeStrength, nullptr,               &Settings::weatherStrength, nullptr,
      &Settings::shadows,  &Settings::shadowSoftness, &Settings::water,     nullptr,                    nullptr,
    };
  }

  const SettingInfo kSettingInfo[kSettingCount] = {
    {"Sharpen", L10N("Nitidez", "Sharpening"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"LightDiffusion", L10N("Difusão de luz", "Light diffusion"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"MotionBlur", L10N("Desfoque de movimento", "Motion blur"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"Vignette", L10N("Vinheta", "Vignette"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"TiltShift", L10N("Efeito miniatura", "Tilt-shift"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"Grade", L10N("Filtro de cor", "Colour grade"), Kind::Choice, 0.0f, 0.0f, kGrades, 7, kGradeLabels},
    {"GradeStrength", L10N("Intensidade do filtro", "Colour grade strength"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"Weather", L10N("Clima e hora do dia", "Weather / time of day"), Kind::Choice, 0.0f, 0.0f, kWeathers, 10, kWeatherLabels},
    {"WeatherStrength", L10N("Intensidade do clima", "Weather strength"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"Gray", L10N("Tela cinza", "Grey screen"), Kind::Choice, 0.0f, 0.0f, kGrays, 3, kGrayLabels},
    {"Shadows", L10N("Sombras", "Shadows"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"ShadowSoftness", L10N("Suavidade das sombras", "Shadow softness"), Kind::Amount, 2.0f, 0.1f, nullptr, 0, nullptr},
    {"Water", L10N("Água", "Water"), Kind::Amount, 1.0f, 0.05f, nullptr, 0, nullptr},
    {"SmoothAnimations", L10N("Animações suaves do mapa", "Smooth map animations"), Kind::Toggle, 0.0f, 0.0f, nullptr, 0, nullptr},
    {"SmoothSprites", L10N("Animações suaves de monstros", "Smooth monster animations"), Kind::Toggle, 0.0f, 0.0f, nullptr, 0, nullptr},
  };


  float GetSetting(const Settings& s, int index) {
    if (kAmounts[index]) return s.*kAmounts[index];
    switch (index) {
      case kGrade: return static_cast<float>(s.grade);
      case kWeather: return static_cast<float>(s.weather);
      case kGray: return static_cast<float>(s.gray);
      case kSmoothAnimations: return s.smoothAnimations ? 1.0f : 0.0f;
      default: return s.smoothSprites ? 1.0f : 0.0f;
    }
  }

  void SetSetting(Settings& s, int index, float value) {
    const SettingInfo& info = kSettingInfo[index];
    if (kAmounts[index]) {
      s.*kAmounts[index] = std::clamp(value, 0.0f, info.max);
      return;
    }
    const int choice = info.kind == Kind::Choice ? std::clamp(static_cast<int>(value + 0.5f), 0, info.count - 1) : 0;
    switch (index) {
      case kGrade: s.grade = static_cast<Grade>(choice); break;
      case kWeather: s.weather = static_cast<Weather>(choice); break;
      case kGray: s.gray = static_cast<Gray>(choice); break;
      case kSmoothAnimations: s.smoothAnimations = value >= 0.5f; break;
      default: s.smoothSprites = value >= 0.5f; break;
    }
  }

  bool Settings::PostProcessing() const {
    return sharpen > 0.0f || diffusion > 0.0f || motionBlur > 0.0f || vignette > 0.0f || tiltShift > 0.0f || (grade != Grade::Off && gradeStrength > 0.0f) ||
           (weather != Weather::Off && weatherStrength > 0.0f) || gray != Gray::Off;
  }

  bool Settings::Bloom() const {
    return diffusion > 0.0f || (weatherStrength > 0.0f && (weather == Weather::Sunrise || weather == Weather::Sunset));
  }

  void ReadSettings(const RoHostApi* host) {
    g_host = host;
    for (int i = 0; i < kSettingCount; ++i) {
      const SettingInfo& info = kSettingInfo[i];
      float value = 0.0f;
      if (info.kind == Kind::Amount) {
        value = static_cast<float>(host->SettingFloat(kName, info.key));
      } else if (info.kind == Kind::Toggle) {
        value = host->SettingBool(kName, info.key) ? 1.0f : 0.0f;
      } else {
        const char* name = host->SettingString(kName, info.key);
        for (int choice = 0; choice < info.count; ++choice) {
          if (std::strcmp(name, info.names[choice]) == 0) value = static_cast<float>(choice);
        }
      }
      SetSetting(g_chosen, i, value);
    }
    g_enhanced = ReadEnhanced();  // read from the file: the host's SettingBool cannot tell a missing table from false
    g_settings = g_enhanced ? g_chosen : Settings();
  }

  void ApplyChosen() {
    g_settings = g_enhanced ? g_chosen : Settings();
    ++g_settingsRevision;
  }

  void LogSettings() {
    const Settings& s = g_chosen;
    if (!g_enhanced) g_host->Log("%s: enhanced graphics off, the game's classic picture (the values below apply when turned on)", kName);
    g_host->Log("%s: sharpen %.2f, diffusion %.2f, motion blur %.2f, vignette %.2f, tilt-shift %.2f, grade %s, weather %s, gray %s, shadows %.2f "
                "(softness %.2f), water %.2f, smooth animations %s, smooth sprites %s",
                kName, s.sharpen, s.diffusion, s.motionBlur, s.vignette, s.tiltShift, kGrades[static_cast<int>(s.grade)],
                kWeathers[static_cast<int>(s.weather)], kGrays[static_cast<int>(s.gray)], s.shadows, s.shadowSoftness, s.water,
                s.smoothAnimations ? "on" : "off", s.smoothSprites ? "on" : "off");
  }
}
