// The plugin's section of the game's settings window ("Gráficos aprimorados", under Gráficos): Yufa's settings
// window (rodecomp Source/Yufa/Settings, SettingsApi.h) asks the section for its rows each time it draws them.
//
// settingswnd::RegisterWindow (hooked) is how the section gets there: the game calls it while it starts
// (CUIRegisterMgr::Load), after the exe's static constructors, and the detour adds the section. CSession::GetTalkType
// (hooked) sees every chat line that starts a command: "/graphics" opens or closes the settings window at the section
// and reports talk type -1, which CGameMode::ExecuteTalkType ignores (as GrfSlashCommand).
//
// The rows, from the top:
// - the Enhanced switch: off draws the game's classic picture, without losing the values below; changing one of them
//   turns it back on;
// - the preset (Presets.h) the values are, or "Personalizada": choosing one loads it;
// - deleting the preset chosen, when it is one of the player's;
// - a name field to save the values as a preset of the player's;
// - the 15 settings, in plugin.toml order.
// Every change applies at once and is saved to plugins\EnhancedGraphics.toml (a slider's when the mouse button is
// released).
//
// Texts are written in Portuguese and English and drawn in the client's language (Yufa's talents::lang).
#include "Section.h"

#include "Presets.h"
#include "Settings.h"

#include "RoPlugin.h"

#include "Client/Session/Session.h"
#include "UI/Window/UIRegisterMgr.h"
#include "Yufa/Settings/SettingsApi.h"
#include "Yufa/Settings/SettingsWnd.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#define L10N(portuguese, english) {{u8##portuguese, u8##english}}

namespace enhanced {
  namespace {
    namespace lang = talents::lang;

    constexpr const char* kCommand = "/graphics";
    constexpr const char* kSectionId = "enhanced-graphics";

    constexpr lang::Text kTitle = L10N("Gráficos aprimorados", "Enhanced graphics");
    constexpr lang::Text kOnInfo =
      L10N("Efeitos modernos de imagem. O /graphics no chat abre esta seção.", "Modern picture effects. /graphics in the chat opens this section.");
    constexpr lang::Text kOffInfo = L10N("Desligado: o jogo mostra o visual clássico. Mudar um valor liga de novo.",
                                         "Off: the game shows its classic picture. Changing a value turns it back on.");
    constexpr lang::Text kSwitch = L10N("Usar gráficos aprimorados", "Use enhanced graphics");
    constexpr lang::Text kSwitchInfo = L10N("Desligado, o jogo usa o visual clássico sem perder os valores abaixo.",
                                            "Off, the game uses its classic picture without losing the values below.");
    constexpr lang::Text kPreset = L10N("Predefinição", "Preset");
    constexpr lang::Text kPresetInfo = L10N("Escolha uma para carregar os valores dela.", "Choose one to load its values.");
    constexpr lang::Text kCustom = L10N("Personalizada", "Custom");
    constexpr lang::Text kDelete = L10N("Excluir predefinição", "Delete preset");
    constexpr lang::Text kDeleteInfo = L10N("Exclui a predefinição escolhida acima, se for uma das suas.",
                                            "Deletes the preset chosen above, if it is one of yours.");
    constexpr lang::Text kDeleteButton = L10N("Excluir", "Delete");
    constexpr lang::Text kSaveAs = L10N("Salvar como predefinição", "Save as a preset");
    constexpr lang::Text kSaveAsInfo = L10N("Dê um nome aos valores abaixo para usá-los de novo.", "Name the values below to use them again.");
    constexpr lang::Text kSave = L10N("Salvar", "Save");
    constexpr lang::Text kSaved = L10N("Predefinição \"%s\" salva.", "Preset \"%s\" saved.");
    constexpr lang::Text kDeleted = L10N("Predefinição \"%s\" excluída.", "Preset \"%s\" deleted.");
    constexpr lang::Text kNotDeleted = L10N("Não foi possível excluir a predefinição.", "The preset could not be deleted.");
    constexpr lang::Text kPercent = L10N("%d%%", "%d%%");

    // What each setting does, in kSettingInfo order.
    constexpr lang::Text kSettingInfoText[kSettingCount] = {
      L10N("Realça os detalhes das texturas e dos sprites.", "Brings out texture and sprite detail."),
      L10N("Áreas claras (sol, magias, lâmpadas) brilham suavemente em volta.", "Bright areas (sun, spells, lamps) glow softly around."),
      L10N("Borra o mundo enquanto a câmera se move, como num filme.", "Blurs the world while the camera moves, like a film."),
      L10N("Escurece os cantos da tela, como a lente de uma câmera.", "Darkens the corners of the screen, like a camera lens."),
      L10N("Desfoca o que está longe do personagem: o mundo parece uma maquete.", "Blurs what is far from your character: the world looks like a model."),
      L10N("Um visual de cores aplicado à imagem.", "A colour look applied to the picture."),
      L10N("Quanto do filtro de cor é aplicado.", "How much of the colour grade is applied."),
      L10N("Uma atmosfera aplicada a todo mapa, sobre a luz do próprio mapa.", "An atmosphere applied to every map, over the map's own light."),
      L10N("Quão forte é o clima escolhido.", "How strong the weather chosen is."),
      L10N("Imagem em tons de cinza: sempre, ou enquanto o personagem está morto.", "A grey picture: always, or while your character is dead."),
      L10N("Sombras reais do chão, construções, árvores e personagens. Só DirectX 9.",
           "Real shadows of the ground, buildings, trees and characters. DirectX 9 only."),
      L10N("Quanto a borda de uma sombra se desfoca com a distância.", "How much a shadow's edge blurs with distance."),
      L10N("Água transparente, com reflexos, ondas e espuma na margem.", "Clear water, with reflections, waves and foam on the shore."),
      L10N("Moinhos, bandeiras e rodas d'água se movem sem saltos.", "Windmills, flags and water wheels move without steps."),
      L10N("Quadros intermediários deixam as animações de monstros e NPCs mais suaves.",
           "In-between frames make monster and NPC animations smoother."),
    };

    enum Row : int {
      kRowSwitch,
      kRowPreset,
      kRowDelete,
      kRowSaveAs,
      kFirstSetting,
      kRowTotal = kFirstSetting + kSettingCount,
    };

    void (*g_registerWindow)(CUIRegisterMgr&);
    int (CSession::*g_getTalkType)(const char*, int*, std::string*);

    // The result of the last preset saved or deleted, shown under the name field.
    std::string g_status;
    // A slider moved: the settings file is written when the mouse button is up again.
    bool g_unsaved;

    void Save() {
      static bool reported;
      g_unsaved = false;
      if (!SaveSettings() && !reported) {
        reported = true;
        g_host->Log("%s: the settings could not be saved to plugins\\%s.toml; they last until the game closes", kName, kName);
      }
    }

    void SaveWhenReleased() {
      if (g_unsaved && GetAsyncKeyState(VK_LBUTTON) >= 0) {
        Save();
      }
    }

    // A setting changed: it is seen at once, which needs the enhanced picture.
    void Edited() {
      g_enhanced = true;
      ApplyChosen();
    }

    bool Same(const Settings& a, const Settings& b) {
      for (int index = 0; index < kSettingCount; ++index) {
        if (std::fabs(GetSetting(a, index) - GetSetting(b, index)) > 0.001f) {
          return false;
        }
      }
      return true;
    }

    // The preset the values are, or -1.
    int CurrentPreset() {
      for (int index = 0; index < presets::Count(); ++index) {
        if (Same(presets::Values(index), g_chosen)) {
          return index;
        }
      }
      return -1;
    }

    int Steps(const SettingInfo& info) {
      return static_cast<int>(std::lround(info.max / info.step));
    }

    const char* Title() {
      return lang::Get(kTitle);
    }

    const char* Description() {
      return lang::Get(g_enhanced ? kOnInfo : kOffInfo);
    }

    int RowCount() {
      SaveWhenReleased();
      return kRowTotal;
    }

    void Describe(int row, settingswnd::RowInfo* info) {
      static std::vector<std::string> names;
      static std::vector<const char*> pointers;
      static const char* choiceTexts[16];
      static char value[32];
      switch (row) {
      case kRowSwitch:
        info->kind = settingswnd::kRowToggle;
        info->title = lang::Get(kSwitch);
        info->description = lang::Get(kSwitchInfo);
        info->value = g_enhanced ? 1 : 0;
        return;
      case kRowPreset:
        names.clear();
        pointers.clear();
        for (int index = 0; index < presets::Count(); ++index) {
          names.push_back(presets::Name(index));
        }
        for (const std::string& name : names) {
          pointers.push_back(name.c_str());
        }
        info->kind = settingswnd::kRowChoice;
        info->title = lang::Get(kPreset);
        info->description = lang::Get(kPresetInfo);
        info->choices = pointers.data();
        info->choiceCount = static_cast<int>(pointers.size());
        info->value = CurrentPreset();
        info->valueText = lang::Get(kCustom);
        return;
      case kRowDelete: {
        const int preset = CurrentPreset();
        info->kind = settingswnd::kRowButton;
        info->title = lang::Get(kDelete);
        info->description = lang::Get(kDeleteInfo);
        info->valueText = lang::Get(kDeleteButton);
        info->disabled = preset < 0 || presets::BuiltIn(preset);
        return;
      }
      case kRowSaveAs:
        info->kind = settingswnd::kRowNameInput;
        info->title = lang::Get(kSaveAs);
        info->description = g_status.empty() ? lang::Get(kSaveAsInfo) : g_status.c_str();
        info->valueText = lang::Get(kSave);
        return;
      default:
        break;
      }
      const int index = row - kFirstSetting;
      if (index < 0 || index >= kSettingCount) {
        return;
      }
      const SettingInfo& setting = kSettingInfo[index];
      info->title = lang::Get(setting.label);
      info->description = lang::Get(kSettingInfoText[index]);
      const float current = GetSetting(g_chosen, index);
      switch (setting.kind) {
      case Kind::Amount:
        info->kind = settingswnd::kRowSlider;
        info->minimum = 0;
        info->maximum = Steps(setting);
        info->value = static_cast<int>(std::lround(current / setting.step));
        std::snprintf(value, sizeof(value), lang::Get(kPercent), static_cast<int>(std::lround(current * 100.0f)));
        info->valueText = value;
        break;
      case Kind::Choice:
        for (int choice = 0; choice < setting.count && choice < 16; ++choice) {
          choiceTexts[choice] = lang::Get(setting.choices[choice]);
        }
        info->kind = settingswnd::kRowChoice;
        info->choices = choiceTexts;
        info->choiceCount = std::min(setting.count, 16);
        info->value = static_cast<int>(current + 0.5f);
        break;
      case Kind::Toggle:
        info->kind = settingswnd::kRowToggle;
        info->value = current != 0.0f ? 1 : 0;
        break;
      }
    }

    void Change(int row, int value) {
      switch (row) {
      case kRowSwitch:
        g_enhanced = value != 0;
        ApplyChosen();
        Save();
        return;
      case kRowPreset:
        if (value >= 0 && value < presets::Count()) {
          g_chosen = presets::Values(value);
          g_status.clear();
          Edited();
          Save();
        }
        return;
      case kRowDelete: {
        const int preset = CurrentPreset();
        if (preset < 0 || presets::BuiltIn(preset)) {
          return;
        }
        const std::string name = presets::Name(preset);
        char line[160];
        std::snprintf(line, sizeof(line), lang::Get(presets::Remove(preset) ? kDeleted : kNotDeleted), name.c_str());
        g_status = line;
        return;
      }
      default:
        break;
      }
      const int index = row - kFirstSetting;
      if (index < 0 || index >= kSettingCount) {
        return;
      }
      const SettingInfo& setting = kSettingInfo[index];
      SetSetting(g_chosen, index, setting.kind == Kind::Amount ? static_cast<float>(value) * setting.step : static_cast<float>(value));
      Edited();
      if (setting.kind == Kind::Amount) {
        g_unsaved = true;
        SaveWhenReleased();
      } else {
        Save();
      }
    }

    void SubmitText(int row, const char* text) {
      if (row != kRowSaveAs) {
        return;
      }
      const char* error = nullptr;
      const int index = presets::Save(text != nullptr ? text : "", g_chosen, &error);
      if (index < 0) {
        g_status = error != nullptr ? error : "";
        return;
      }
      char line[160];
      std::snprintf(line, sizeof(line), lang::Get(kSaved), presets::Name(index));
      g_status = line;
    }

    // "Restaurar padrão" under Gráficos: plugin.toml's defaults, enhanced graphics on.
    void Reset() {
      Settings defaults;
      if (!DefaultSettings(defaults)) {
        return;
      }
      g_chosen = defaults;
      g_status.clear();
      Edited();
      Save();
    }

    const settingswnd::Section kSection = {
      kSectionId, "graphics", &Title, &Description, &RowCount, &Describe, &Change, &SubmitText, &Reset,
    };

    void RegisterWindowDetour(CUIRegisterMgr& registry) {
      g_registerWindow(registry);
      settingswnd::RegisterSection(&kSection);
    }

    struct SessionHook : CSession {
      int GetTalkTypeDetour(const char* text, int* talkType, std::string* parts) {
        if (text && _stricmp(text, kCommand) == 0) {
          settingswnd::RegisterSection(&kSection);
          settingswnd::ToggleSection(kSectionId);
          *talkType = -1;
          return -1;
        }
        return (this->*g_getTalkType)(text, talkType, parts);
      }
    };
  }

  bool InstallSection(const RoHostApi* host) {
    return ro::Hook(host, &settingswnd::RegisterWindow, &RegisterWindowDetour, g_registerWindow, kName) &&
           ro::Hook(host, &CSession::GetTalkType, &SessionHook::GetTalkTypeDetour, g_getTalkType, kName);
  }
}
