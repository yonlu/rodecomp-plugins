// The /graphics panel. CSession::GetTalkType (hooked) sees every chat line that starts a command: for "/graphics" it
// opens or closes the panel and reports talk type -1, which CGameMode::ExecuteTalkType ignores (as GrfSlashCommand).
//
// The panel is a CUIFrameWnd registered with the game's CUIRegisterMgr under its own window id, the way the game's
// newer windows are (the game settings window): UIWindowMgr::EnsureWindow creates it, draws it with the interface and
// routes the mouse to it, and CloseWindow destroys it. It is built like that window, from the game's own controls and
// skin bitmaps (CUIGameSettingsUI::OnCreate, CUIGroupSound::OnCreate): the skin's background and border colours, title
// bar, close button, button bar, buttons and check box, so it follows the player's skin. The sliders are a control of
// this plugin that draws the game's slider bitmaps: the game's CUIHScrollBar constructor is inlined into its callers.
//
// Above the settings: the Enhanced switch (off draws the game's classic picture; changing any setting turns it back
// on), and the presets (Presets.h): pick one with the arrows and load it, or type a name and save the current values.
//
// The game settings window's Graphics page (GameSettingsUI::CUIGraphicsPage::OnCreate, hooked) gets one more row
// under the trilinear filter: the same Enhanced switch, and a button that opens this panel. The page stacks its rows
// and calls Apply and Refresh on each as a CUIGroup, so the row is one.
//
// Texts are written in Portuguese and English and drawn in the client's language (Yufa's talents::lang).
#include "Panel.h"

#include "Presets.h"
#include "Settings.h"

#include "RoPlugin.h"

#include "Client/Session/Session.h"
#include "Render/Renderer.h"
#include "UI/Buttons/UIRadioButton.h"
#include "UI/Edit/UIEditCtrl.h"
#include "UI/GameSettings/GameSettingsUI.h"
#include "UI/Text/UIStaticTextControl.h"
#include "UI/Window/FrameSkin.h"
#include "UI/Window/UIControl.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIRegisterMgr.h"
#include "UI/Window/UIWindowMgr.h"
#include "UI/Window/WindowId.h"

#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <functional>
#include <string>

#define L10N(portuguese, english) {{u8##portuguese, u8##english}}

namespace enhanced {
  namespace {
    namespace lang = talents::lang;

    constexpr int kPanelId = 10900;  // unused by the game (its ids end at 10033)
    constexpr const char* kCommand = "/graphics";

    constexpr int kWidth = 484;
    constexpr int kTitle = 17;       // the skin's title bar
    constexpr int kRow = 22;
    constexpr int kTop = kTitle + 9;
    constexpr int kHeaderRows = 3;   // the switch, the preset, "save as"
    constexpr int kSettingsTop = kTop + kRow * kHeaderRows + 8;
    constexpr int kLabelX = 12;
    constexpr int kControlX = 208;
    constexpr int kControlWidth = 150;
    constexpr int kControlHeight = 13;
    constexpr int kValueX = kControlX + kControlWidth + 8;
    constexpr int kButtonBar = 28;   // the skin's button bar, with the 20 pixel buttons 4 above the bottom
    constexpr int kHeight = kSettingsTop + kRow * kSettingCount + 6 + kButtonBar;
    constexpr int kFont = 12;
    constexpr int kNameMaximum = 24;
    constexpr DWORD kStatusTime = 4000;  // ms a message stays in the button bar

    constexpr std::uint32_t kTransparent = 0xFFFF00FF;  // the interface's colour key
    constexpr std::uint32_t kBoxFill = 0xFFFFFF, kBoxBorder = 0xC6C6C6;  // the game's combo box (CUIComboBox::Paint)
    constexpr std::uint32_t kInactive = 0x8C8C8C;  // a setting's text while the classic picture is drawn

    constexpr lang::Text kTitleText = L10N("Gráficos aprimorados", "Enhanced Graphics");
    constexpr lang::Text kEnhancedLabel = L10N("Gráficos aprimorados", "Enhanced graphics");
    constexpr lang::Text kOn = L10N("Ligado", "On");
    constexpr lang::Text kOff = L10N("Desligado: visual clássico", "Off: the classic look");
    constexpr lang::Text kPresetLabel = L10N("Predefinição", "Preset");
    constexpr lang::Text kSaveAsLabel = L10N("Salvar como", "Save as");
    constexpr lang::Text kLoad = L10N("Carregar", "Load");
    constexpr lang::Text kDelete = L10N("Excluir", "Delete");
    constexpr lang::Text kSave = L10N("Salvar", "Save");
    constexpr lang::Text kReset = L10N("Restaurar padrão", "Reset all");
    constexpr lang::Text kClose = L10N("Fechar", "Close");
    constexpr lang::Text kLoaded = L10N("Predefinição \"%s\" carregada.", "Preset \"%s\" loaded.");
    constexpr lang::Text kSaved = L10N("Predefinição \"%s\" salva.", "Preset \"%s\" saved.");
    constexpr lang::Text kDeleted = L10N("Predefinição \"%s\" excluída.", "Preset \"%s\" deleted.");
    constexpr lang::Text kNotDeleted = L10N("Não foi possível excluir a predefinição.", "The preset could not be deleted.");
    constexpr lang::Text kBuiltInKept = L10N("As predefinições padrão não podem ser excluídas.", "Built-in presets cannot be deleted.");
    constexpr lang::Text kAdvanced = L10N("Avançado...", "Advanced...");
    constexpr lang::Text kSwitchOn = L10N("Ligar", "On");

    CUIRegisterMgr* (*g_registerMgr)();
    int (CSession::*g_getTalkType)(const char*, int*, std::string*);
    void (GameSettingsUI::CUIGraphicsPage::*g_graphicsPageOnCreate)(int, int);

    void Save() {
      static bool reported;
      if (!SaveSettings() && !reported) {
        reported = true;
        g_host->Log("%s: the settings could not be saved to plugins\\%s.toml; they last until the game closes", kName, kName);
      }
    }

    void SyncSwitches();

    // The player turned the enhanced picture on or off, from the panel or the game settings window.
    void SetEnhanced(bool enhanced) {
      if (g_enhanced == enhanced) return;
      g_enhanced = enhanced;
      ApplyChosen();
      Save();
      SyncSwitches();
    }

    // A setting changed: it is seen at once, which needs the enhanced picture.
    void Edited() {
      if (!g_enhanced) {
        g_enhanced = true;
        SyncSwitches();
      }
      ApplyChosen();
    }

    void TogglePanel();

    // A slider over one Amount setting, drawn with the skin's horizontal scroll bar: its track tiled across the
    // control and its three-piece handle at the value.
    class Slider : public CUIControl {
    public:
      Slider(int setting, std::function<void()> changed) : m_setting(setting), m_changed(std::move(changed)) {
      }

      void LoadSkin(bool resolveSkin) override {
        m_track = this->LoadBitmapResource("유저인터페이스\\scroll1mid.bmp", resolveSkin);
        m_handle[0] = this->LoadBitmapResource("유저인터페이스\\scroll1bar_left.bmp", resolveSkin);
        m_handle[1] = this->LoadBitmapResource("유저인터페이스\\scroll1bar_mid.bmp", resolveSkin);
        m_handle[2] = this->LoadBitmapResource("유저인터페이스\\scroll1bar_right.bmp", resolveSkin);
        m_handleWidth = 0;
        for (CBitmapRes* piece : m_handle) {
          if (piece) m_handleWidth += piece->image.width;
        }
        if (m_handleWidth <= 0) m_handleWidth = 8;  // a skin without the bitmaps: Paint draws plain boxes
      }

      void Paint() override {
        this->ClearSurface(kTransparent);
        const int width = this->geometry.width, height = this->geometry.height;
        if (CBitmapRes* track = m_track; track && track->image.width > 0) {
          // As CUIHScrollBar::Paint: whole tiles, then one flush with the right edge. A tile drawn past the edge is
          // not clipped; its overflow lands on the start of the next row.
          const int tile = track->image.width;
          for (int x = 0; x < width - tile; x += tile) this->DrawBitmap(x, 0, track, 0);
          this->DrawBitmap(width - tile, 0, track, 0);
        } else {
          this->FillRegion(0, height / 2 - 2, width, 4, kBoxBorder);
        }
        const SettingInfo& info = kSettingInfo[m_setting];
        int x = static_cast<int>(GetSetting(g_chosen, m_setting) / info.max * (width - m_handleWidth) + 0.5f);
        if (m_handle[0] || m_handle[1] || m_handle[2]) {
          for (CBitmapRes* piece : m_handle) {
            if (!piece) continue;
            this->DrawBitmap(x, 0, piece, 0);
            x += piece->image.width;
          }
        } else {
          this->FillRegion(x, 0, m_handleWidth, height, 0x808080);
        }
      }

      void OnLBtnDown(int x, int) override {
        g_windowMgr.SetCapture(this);
        this->Slide(x);
      }

      void OnMouseMove(int x, int) override {
        if (g_windowMgr.Capture() == this) this->Slide(x);
      }

      void OnLBtnUp(int, int) override {
        if (g_windowMgr.Capture() != this) return;
        g_windowMgr.ReleaseCapture();
        Save();  // once per drag, not per step
      }

    private:
      int m_setting;
      std::function<void()> m_changed;
      CResPtr<CBitmapRes> m_track;
      CResPtr<CBitmapRes> m_handle[3];
      int m_handleWidth = 8;

      void Slide(int x) {
        const SettingInfo& info = kSettingInfo[m_setting];
        const int travel = std::max(this->geometry.width - m_handleWidth, 1);
        const float position = std::clamp(static_cast<float>(x - m_handleWidth / 2) / travel, 0.0f, 1.0f);
        const float value = std::round(position * info.max / info.step) * info.step;
        if (value == GetSetting(g_chosen, m_setting)) return;
        SetSetting(g_chosen, m_setting, value);
        m_changed();
      }
    };

    CUICheckBox* NewCheckBox(std::function<void(bool)> checked) {
      CUICheckBox* box = new CUICheckBox();
      box->SetSize(10, 10);
      box->SetOnCheck(std::move(checked));
      box->SetImages("유저인터페이스\\checkbox_0.bmp", "유저인터페이스\\checkbox_1.bmp", "유저인터페이스\\checkbox_0.bmp", "유저인터페이스\\checkbox_0.bmp");
      return box;
    }

    CUIBasicButton* NewButton(const char* text, std::function<void()> clicked) {
      CUIBasicButton* button = new CUIBasicButton();
      button->Create(42, 20);
      button->SetOnClick(std::move(clicked));
      button->SetText(text);
      button->SetAutoWidth(true);
      return button;
    }

    class GraphicsPanel : public CUIFrameWnd {
    public:
      void Initialize() override {
        this->m_ownsBackgroundColor = true;  // CUIRegisterMgr puts the window back where it was last closed
        this->m_ownsBorderColor = false;
        this->m_resolveSkin = true;
        this->Resize(kWidth, kHeight);
        this->Move((g_renderer->viewport.width - kWidth) / 2, (g_renderer->viewport.height - kHeight) / 2);
        this->OnCreate(kWidth, kHeight);
        this->SetSkinColors(0, 0, 3, 1);  // the palette cells of the game settings window
        this->m_buttonBarStyle = 3;
      }

      void OnCreate(int, int) override {
        m_titleBar = new CUITitleBar();
        m_titleBar->SetSize(kWidth, kTitle);
        m_titleBar->Move(0, 0);
        m_titleBar->SetImages("유저인터페이스\\basic_interface\\titlebar_left.bmp", "유저인터페이스\\basic_interface\\titlebar_mid.bmp",
                              "유저인터페이스\\basic_interface\\titlebar_right.bmp");
        this->AddChild(m_titleBar);

        CUIStaticText* title = new CUIStaticText();
        title->SetSize(kWidth - 40, kTitle);
        title->Move(8, 0);
        title->SetText(lang::Get(kTitleText));
        title->SetFitText(false);
        title->SetAlign(0, 6);
        title->SetFontHeight(kFont);
        title->SetBold(0);
        title->SetColor(0);
        title->SetShadow(true, 0xFFFFFF);
        m_titleBar->titleText = title;
        m_titleBar->AddChild(title);

        CUIImageButton* close = new CUIImageButton();
        close->SetSize(11, 11);
        close->Move(kWidth - 14, 3);
        close->SetOnClick([] { g_windowMgr.CloseWindow(kPanelId); });
        close->SetImages("유저인터페이스\\basic_interface\\sys_close_off.bmp", "유저인터페이스\\basic_interface\\sys_close_on.bmp",
                         "유저인터페이스\\basic_interface\\sys_close_on.bmp", "유저인터페이스\\basic_interface\\sys_close_off.bmp");
        m_titleBar->SetSecondButton(close);

        this->CreateHeader();

        for (int i = 0; i < kSettingCount; ++i) {
          const SettingInfo& info = kSettingInfo[i];
          const int y = kSettingsTop + i * kRow + (kRow - kControlHeight) / 2;
          if (info.kind == Kind::Amount) {
            Slider* slider = new Slider(i, [this] { this->Edit(); });
            slider->SetSize(kControlWidth, kControlHeight);
            slider->Move(kControlX, y);
            slider->LoadSkin(false);
            this->AddChild(slider);
          } else if (info.kind == Kind::Choice) {
            auto cycle = [this, i](int step) {
              const int count = kSettingInfo[i].count;
              SetSetting(g_chosen, i, static_cast<float>((static_cast<int>(GetSetting(g_chosen, i)) + step + count) % count));
              this->Commit();
            };
            m_arrowWidth = std::max(m_arrowWidth, this->Arrow(y, "유저인터페이스\\scroll1left.bmp", -1, cycle));
            m_arrowWidth = std::max(m_arrowWidth, this->Arrow(y, "유저인터페이스\\scroll1right.bmp", 1, cycle));
          } else {
            CUICheckBox* box = NewCheckBox([this, i](bool checked) {
              SetSetting(g_chosen, i, checked ? 1.0f : 0.0f);
              this->Commit();
            });
            box->Move(kControlX, y + 1);
            box->checked = GetSetting(g_chosen, i) != 0.0f;
            this->AddChild(box);
            m_boxes[i] = box;
          }
        }

        CUIBasicButton* reset = NewButton(lang::Get(kReset), [this] {
          Settings defaults = g_chosen;
          if (!DefaultSettings(defaults)) return;
          g_chosen = defaults;
          this->SyncBoxes();
          this->Commit();
        });
        reset->Move(5, kHeight - 24);
        this->AddChild(reset);
        m_resetRight = 5 + reset->geometry.width;
        CUIBasicButton* closeButton = NewButton(lang::Get(kClose), [] { g_windowMgr.CloseWindow(kPanelId); });
        closeButton->Move(kWidth - 5 - closeButton->geometry.width, kHeight - 24);
        this->AddChild(closeButton);
        m_closeLeft = closeButton->geometry.x;
      }

      void Paint() override {
        this->CUIFrameWnd::Paint();  // the skin's background, border and button bar
        const std::uint32_t text = g_enhanced ? 0 : kInactive;

        // The header: the switch, the preset, "save as".
        this->DrawTextAt(kLabelX, kTop + 5, lang::Get(kEnhancedLabel), 0, 0, kFont, 0, 1, 0);
        this->DrawTextAt(kControlX + 16, kTop + 5, lang::Get(g_enhanced ? kOn : kOff), 0, 0, kFont, 0, 0, 0);
        this->DrawTextAt(kLabelX, kTop + kRow + 5, lang::Get(kPresetLabel), 0, 0, kFont, 0, 0, 0);
        this->DrawChoiceBox(kTop + kRow, presets::Name(m_preset));
        this->DrawTextAt(kLabelX, kTop + 2 * kRow + 5, lang::Get(kSaveAsLabel), 0, 0, kFont, 0, 0, 0);
        this->FillRegion(kLabelX, kSettingsTop - 5, kWidth - 2 * kLabelX, 1, kBoxBorder);

        for (int i = 0; i < kSettingCount; ++i) {
          const SettingInfo& info = kSettingInfo[i];
          const int y = kSettingsTop + i * kRow;
          const float value = GetSetting(g_chosen, i);
          this->DrawTextAt(kLabelX, y + 5, lang::Get(info.label), 0, 0, kFont, text, 0, 0);
          if (info.kind == Kind::Amount) {
            char number[16];
            std::snprintf(number, sizeof(number), "%.2f", value);
            this->DrawTextAt(kValueX, y + 5, number, 0, 0, kFont, text, 0, 0);
          } else if (info.kind == Kind::Choice) {
            this->DrawChoiceBox(y, lang::Get(info.choices[static_cast<int>(value)]), text);
          }
        }

        if (!m_status.empty()) {
          const int width = this->TextWidth(m_status.c_str(), 0, 0, kFont, 0, 0);
          const int x = std::max(m_resetRight + 6, (m_resetRight + m_closeLeft - width) / 2);
          this->DrawTextAt(x, kHeight - 20, m_status.c_str(), 0, 0, kFont, 0, 0, 0);
        }
      }

      // Every frame: a message in the button bar goes away after a while.
      void OnProcess() override {
        if (!m_status.empty() && GetTickCount() - m_statusStart >= kStatusTime) {
          m_status.clear();
          this->Invalidate();
        }
      }

      // Controls pass the clicks they do not use to their parent: only the title bar drags the window.
      void OnLBtnDown(int x, int y) override {
        if (m_titleBar->IsPointInside(x, y)) this->UIFrameWnd::OnLBtnDown(x, y);
      }

      // Enter in the name field saves the preset; anywhere else it does nothing (the frame window would send its
      // default command).
      int SendMsg(UIWindow* sender, int message, std::intptr_t a, std::intptr_t b, std::intptr_t c, std::intptr_t d) override {
        if (message == UM_DEFPUSH) {
          if (sender == m_name) this->SavePreset();
          return 0;
        }
        return this->CUIFrameWnd::SendMsg(sender, message, a, b, c, d);
      }

      // The Enhanced switch changed elsewhere (the game settings window), or was turned on by an edit here.
      void SyncSwitch() {
        if (m_enhancedBox) m_enhancedBox->checked = g_enhanced;
        this->InvalidateChildren();
      }

    private:
      CUITitleBar* m_titleBar = nullptr;
      CUICheckBox* m_enhancedBox = nullptr;
      CUICheckBox* m_boxes[kSettingCount] = {};
      UIEditCtrl* m_name = nullptr;
      int m_arrowWidth = 0;
      int m_preset = 2;  // the balanced look, the defaults
      int m_resetRight = 0, m_closeLeft = kWidth;
      std::string m_status;
      DWORD m_statusStart = 0;

      void CreateHeader() {
        const int boxY = (kRow - 10) / 2 + 1;
        m_enhancedBox = NewCheckBox([](bool checked) { SetEnhanced(checked); });
        m_enhancedBox->Move(kControlX, kTop + boxY);
        m_enhancedBox->checked = g_enhanced;
        this->AddChild(m_enhancedBox);

        const int presetY = kTop + kRow + (kRow - kControlHeight) / 2;
        auto cycle = [this](int step) {
          const int count = presets::Count();
          m_preset = (m_preset + step + count) % count;
          this->InvalidateChildren();
        };
        m_arrowWidth = std::max(m_arrowWidth, this->Arrow(presetY, "유저인터페이스\\scroll1left.bmp", -1, cycle));
        m_arrowWidth = std::max(m_arrowWidth, this->Arrow(presetY, "유저인터페이스\\scroll1right.bmp", 1, cycle));

        CUIBasicButton* load = NewButton(lang::Get(kLoad), [this] { this->LoadPreset(); });
        load->Move(kValueX, kTop + kRow + 1);
        this->AddChild(load);
        CUIBasicButton* remove = NewButton(lang::Get(kDelete), [this] { this->DeletePreset(); });
        remove->Move(kValueX + load->geometry.width + 4, kTop + kRow + 1);
        this->AddChild(remove);

        m_name = new UIEditCtrl();
        m_name->SetSize(kControlWidth, 18);
        m_name->Move(kControlX, kTop + 2 * kRow + 2);
        m_name->maximum = kNameMaximum;
        m_name->Background(255, 255, 255);
        m_name->Border(170, 170, 170);
        m_name->flat = 0;
        this->AddChild(m_name);
        CUIBasicButton* save = NewButton(lang::Get(kSave), [this] { this->SavePreset(); });
        save->Move(kValueX, kTop + 2 * kRow + 1);
        this->AddChild(save);
      }

      // The box between a row's two arrows, with `name` centred in it.
      void DrawChoiceBox(int rowTop, const char* name, std::uint32_t color = 0) {
        const int x = kControlX + m_arrowWidth + 2, width = kControlWidth - 2 * (m_arrowWidth + 2);
        this->FillRegion(x, rowTop + 3, width, kRow - 6, kBoxFill);
        this->DrawRectOutline(x, rowTop + 3, width, kRow - 6, kBoxBorder);
        this->DrawTextAt(x + (width - this->TextWidth(name, 0, 0, kFont, 0, 0)) / 2, rowTop + 5, name, 0, 0, kFont, color, 0, 0);
      }

      // One arrow of a choice row, sized to its bitmap; returns its width.
      int Arrow(int y, const char* image, int step, std::function<void(int)> clicked) {
        CUIImageButton* arrow = new CUIImageButton();
        arrow->SetSize(kControlHeight, kControlHeight);
        arrow->SetOnClick([clicked, step] { clicked(step); });
        arrow->SetImages(image, image, image, image);
        if (CBitmapRes* bitmap = arrow->images[0]; bitmap && bitmap->image.width > 0) {
          arrow->Resize(bitmap->image.width, bitmap->image.height);
        }
        arrow->Move(step < 0 ? kControlX : kControlX + kControlWidth - arrow->geometry.width, y);
        this->AddChild(arrow);
        return arrow->geometry.width;
      }

      void SyncBoxes() {
        for (int i = 0; i < kSettingCount; ++i) {
          if (m_boxes[i]) m_boxes[i]->checked = GetSetting(g_chosen, i) != 0.0f;
        }
      }

      void Status(const char* text, const char* name = nullptr) {
        char line[160];
        std::snprintf(line, sizeof(line), text, name ? name : "");
        m_status = line;
        m_statusStart = GetTickCount();
        this->Invalidate();
      }

      // A slider moved: shown at once, saved when the drag ends.
      void Edit() {
        Edited();
        this->InvalidateChildren();
      }

      void Commit() {
        this->Edit();
        Save();
      }

      void LoadPreset() {
        g_chosen = presets::Values(m_preset);
        this->SyncBoxes();
        this->Commit();
        Status(lang::Get(kLoaded), presets::Name(m_preset));
      }

      void DeletePreset() {
        if (presets::BuiltIn(m_preset)) {
          Status(lang::Get(kBuiltInKept));
          return;
        }
        const std::string name = presets::Name(m_preset);
        if (!presets::Remove(m_preset)) {
          Status(lang::Get(kNotDeleted));
          return;
        }
        m_preset = std::min(m_preset, presets::Count() - 1);
        Status(lang::Get(kDeleted), name.c_str());
        this->InvalidateChildren();
      }

      void SavePreset() {
        const char* typed = m_name->Text();
        const char* error = nullptr;
        const int index = presets::Save(typed ? typed : "", g_chosen, &error);
        if (index < 0) {
          Status(error);
          return;
        }
        m_preset = index;
        m_name->SetText("");
        Status(lang::Get(kSaved), presets::Name(index));
        this->InvalidateChildren();
      }
    };

    // The row added to the game settings window's Graphics page: the Enhanced switch and the button to the panel,
    // laid out like the page's own rows (CUIGroupTrilinear::OnCreate). It applies at once, not with Apply.
    class EnhancedRow : public GameSettingsUI::CUIGroup {
    public:
      static EnhancedRow* s_shown;

      EnhancedRow() : CUIGroup() {
        s_shown = this;
      }

      ~EnhancedRow() override {
        if (s_shown == this) s_shown = nullptr;
      }

      void OnCreate(int, int) override {
        if (m_box) return;
        m_title = this->Text(19, 130, lang::Get(kEnhancedLabel), true);
        m_box = NewCheckBox([](bool checked) { SetEnhanced(checked); });
        m_box->Move(151, 13);
        this->AddChild(m_box);
        this->Text(167, 90, lang::Get(kSwitchOn), false);
        CUIBasicButton* advanced = NewButton(lang::Get(kAdvanced), [] {
          if (!g_windowMgr.LookupWindow(static_cast<WindowId>(kPanelId))) TogglePanel();
        });
        advanced->Move(270, 8);
        this->AddChild(advanced);
      }

      void OnInit() override {
        this->Refresh();
      }

      void Apply() override {
      }

      void Refresh() override {
        if (m_box) {
          m_box->checked = g_enhanced;
          m_box->Invalidate();
        }
      }

    private:
      CUICheckBox* m_box = nullptr;

      CUIStaticText* Text(int x, int width, const char* text, bool bold) {
        CUIStaticText* label = new CUIStaticText();
        label->SetSize(width, 13);
        label->Move(x, 12);
        label->SetText(text);
        label->SetFitText(0);
        label->SetAlign(0, 0);
        label->SetFont(std::string("Gulim"));
        label->SetFontHeight(12);
        label->SetBold(bold ? 1 : 0);
        label->SetColor(0);
        label->SetShadow(0, 0xFFFFFF);
        label->SetOutline(0, 0xFFFFFF);
        this->AddChild(label);
        return label;
      }
    };
    EnhancedRow* EnhancedRow::s_shown;

    void SyncSwitches() {
      if (UIWindow* panel = g_windowMgr.LookupWindow(static_cast<WindowId>(kPanelId))) static_cast<GraphicsPanel*>(panel)->SyncSwitch();
      if (EnhancedRow::s_shown) EnhancedRow::s_shown->Refresh();
    }

    void TogglePanel() {
      static bool registered;
      if (!registered) {
        registered = true;
        g_registerMgr()->Register(kPanelId, []() -> CUIFrameWnd* { return new GraphicsPanel(); });
      }
      if (g_windowMgr.LookupWindow(static_cast<WindowId>(kPanelId))) {
        g_windowMgr.CloseWindow(kPanelId);
      } else {
        g_windowMgr.EnsureWindow(kPanelId);
      }
    }

    struct SessionHook : CSession {
      int GetTalkTypeDetour(const char* text, int* talkType, std::string* parts) {
        if (text && _stricmp(text, kCommand) == 0) {
          TogglePanel();
          *talkType = -1;
          return -1;
        }
        return (this->*g_getTalkType)(text, talkType, parts);
      }
    };

    struct GraphicsPageHook : GameSettingsUI::CUIGraphicsPage {
      void OnCreateDetour(int width, int height) {
        (this->*g_graphicsPageOnCreate)(width, height);
        // Under the trilinear filter row, the page's last (0..224 of its 288 pixels).
        EnhancedRow* row = new EnhancedRow();
        row->SetSize(400, 32);
        row->Move(0, 224);
        this->AddChild(row);
      }
    };
  }

  bool InstallPanel(const RoHostApi* host) {
    // The exe's Singleton<CUIRegisterMgr>::GetInstance: the header's inline copy would use its own instance in this DLL.
    g_registerMgr = reinterpret_cast<CUIRegisterMgr* (*)()>(host->Resolve("?GetInstance@?$Singleton@VCUIRegisterMgr@@@@SAPAVCUIRegisterMgr@@XZ"));
    if (!g_registerMgr) {
      host->Log("%s: Singleton<CUIRegisterMgr>::GetInstance not found", kName);
      return false;
    }
    if (!ro::Hook(host, &CSession::GetTalkType, &SessionHook::GetTalkTypeDetour, g_getTalkType, kName)) return false;
    // Without the game settings row the panel still works from /graphics.
    if (!ro::HookVirtual(host, "?OnCreate@CUIGraphicsPage@GameSettingsUI@@UAEXHH@Z", &GraphicsPageHook::OnCreateDetour, g_graphicsPageOnCreate, kName)) {
      host->Log("%s: the game settings window gets no Enhanced graphics row", kName);
    }
    return true;
  }
}
