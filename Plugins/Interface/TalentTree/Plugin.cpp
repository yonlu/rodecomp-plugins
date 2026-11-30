// A talent window: the three talent trees of the character's job line side by side in one frame window, with arrows
// from a talent to the one it unlocks. It works like the skill window's tree. A left click plans one more rank and
// the Apply and Reset buttons of the button bar send or drop the planned ranks (UINewSkillListWnd's btn_apply and
// btn_reset). The talent under the cursor and the one it requires get the skill tree's highlight box
// (UINewSkillListWnd::DrawSkillTree) and the talent's name as a tooltip. A right click opens the game's own skill
// description window (UISkillDescribeWnd) with the talent's text: its two text viewers are filled here as its
// UM_SKILLDESCRIBE handler fills them for a skill, with each text broken between words first, since the viewers
// break a long line inside a word.
// What the trees hold comes from TalentData.h; the character's line, points and ranks are the server's, which
// TalentNet.h asks for and receives (its two hooks are listed in TalentNet.cpp). The window draws them as they are
// and redraws whenever the server sends them again, whatever the cause (Apply, a job level, a job change, a GM
// command). Apply sends the planned ranks and both buttons stay disabled until the server answers; a refusal is told
// in the chat window, with the talent the server names. While the server has sent nothing, says the job has no trees
// or names a line this plugin lacks, the window says so instead of drawing trees. Every text is in Lang.h's
// languages.
//
// Talents and trees have their own icons, 24x24 textures in the shapes Ragnarok Online gives its skill icons
// (data/texture/talenttree/icons/<name>.bmp).
// Each tree is drawn on its background picture, a texture the game's resource manager finds in the data folder or in
// a GRF (data/texture/talenttree/<name>.bmp, 208x388: the tree's panel under its header). A tree without one gets a
// plain tinted panel. The trees' pictures are in this plugin's data folder: the plugin manager installs the DLL
// only, so they are copied into the client's data folder or packed in a GRF by hand. The bar at the bottom is the
// skill window's (skill_botbar_*.bmp), the one its Apply and Reset buttons were drawn for.
//
// The window is a class of this plugin, TalentWnd, derived from CUIFrameWnd and registered with the game's
// CUIRegisterMgr under a window id the game does not use. From then on the game treats it as one of its own:
// UIWindowMgr::EnsureWindow creates it (its default case), CloseWindow and Esc close it, and CUIRegisterMgr remembers
// where the player left it.
//
// Hooks:
// - CUIRegisterMgr::Load (run once from InitializeManagers): registers the window first, so Load also reads its saved
//   position. If that hook never ran, the command registers it on first use.
// - CSession::GetTalkType: the Command setting toggles the window while in game and reports talk type -1 with offset
//   -1, which the chat window passes on without doing anything (as GrfSlashCommand does). Followed by "knight" or
//   "priest" it shows that line's trees as a preview, whatever the character's job: no rank, no point, nothing to
//   plan, and the title and the bottom bar say it is one. The preview ends when the window closes.
// - UIWindowMgr::EnsureWindow: a map change deletes every window (UIWindowMgr::ClearMapWindows) and the game only
//   reopens a fixed list of its own. When the talent window was open at that moment, it is reopened right after the
//   game recreates WID_BASICINFOWND, where the game reopens the others.
//
// The window's key is one of the game's own interface hotkeys, a row of its key settings window (UIHotKeyWnd) that
// the player changes like any other. The game keeps those in Lua (Lua Files\HotKey: HOTKEY_2 is the Interface tab,
// one entry per index with its default KEY1, modifier KEY2 and the row's text EXE; BEHAVIOR_TO_WINDOWID gives a
// window's index, for the "(Alt + T)" in tooltips) and saves what the player changed by index in
// SaveData\UserKeys.lua. Hooks:
// - CSession::LoadLuaDataFiles (once, while the game starts): after it, a Lua chunk appends the talent entry to
//   HOTKEY_2 with the DefaultKey setting as its default, takes that key from every game default that has it (Alt+T
//   is the homunculus's standby: its row then shows no key, for the player to choose one), and names the entry's
//   index for the talent window in BEHAVIOR_TO_WINDOWID. The game's own close button then shows the key too
//   (UIButton::OnMouseHover).
// - CSession::HotkeyCount and CSession::HotkeyIndex (the rows of a tab, and a row's index): the game's rows of the
//   Interface tab would not show the entry, or not let it be chosen. It hides fixed indexes (HiddenInterfaceIndex in
//   UserHotkeyMgr.cpp, among them 62, the first free index of a client whose HotKey file ends at 61). And it counts
//   an entry without a text as a row but does not draw it (UIHotKeyWnd::Paint), so every row after one is drawn a
//   line above the line a click selects (UIHotKeyWnd::RowFromPoint). The rows are therefore listed here, once the
//   entry is added: the game's own rows that have a text, then the talent entry if it is not among them. While that
//   list is the game's own, the two detours only pass on.
// - UIWindowMgr::ProcessShortcutKey (a key pressed in game, outside a text field): its switch has no case for an
//   index the game does not know, so the detour toggles the window itself, under the conditions ProcessShortcutKey
//   sets before that switch. It compares the key pressed with the entry's current key (Lua's GetHotKey: the
//   player's, else the default) instead of asking which entry the key belongs to as the game does
//   (GetBehaviorOfHotKey2): that search of a tab ends at the first entry without a text, and a client whose message
//   file lacks one (Projeto Yufa's has no MSI_HK_EQUIPMENT_PROPERTIES, index 61) never reaches the entries after it.
//
// The MenuButton setting adds a button to the menu below the HP/SP bars, through MenuButtons' API (it owns that
// menu's grid): data/texture/talenttree/menu.bmp and menu_press.bmp, 32x34 in the shape of the game's menu icons.
#include "RoPlugin.h"

#include "Lang.h"
#include "MenuButtonsApi.h"
#include "TalentData.h"
#include "TalentNet.h"

#include "Client/Input/InputCharset.h"
#include "Client/Input/Language.h"
#include "Client/Mode/CMode.h"
#include "Client/Mode/ModeMgr.h"
#include "Client/Replay/Replay.h"
#include "Client/Session/Session.h"
#include "Contents/Hotkeys/HotkeyInfo.h"
#include "Contents/InstantVar.h"
#include "Render/Renderer.h"
#include "Resource/Bitmap/BitmapResource.h"
#include "Resource/Bitmap/TextureNames.h"
#include "Resource/ResourceMgr.h"
#include "Script/LuaScript.h"
#include "UI/Buttons/UIBitmapButton.h"
#include "UI/GameSettings/UIHotKeyWnd.h"
#include "UI/Lists/UIScrollBar.h"
#include "UI/Skill/UISkillDescribeWnd.h"
#include "UI/Text/UITextViewer.h"
#include "UI/Text/UITransBalloonText.h"
#include "UI/Window/FrameSkin.h"
#include "UI/Window/UIEnums.h"
#include "UI/Window/UIRegisterMgr.h"
#include "UI/Window/UIWindowMgr.h"
#include "UI/Window/WindowId.h"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <set>
#include <string>
#include <vector>

#define L10N(portuguese, english) {{u8##portuguese, u8##english}}

// UIWindowMgr.cpp's, which no header declares: ProcessShortcutKey answers no key while its option 5 is set.
extern CInstantVar g_modalFrameOptions;

namespace {
  constexpr const char* kName = "TalentTree";
  // Not a window of the game: CUIRegisterMgr's own ids are 10001 to 10033, and UIWindowMgr::policy (which every
  // button asks before sending its command) ends at 10040.
  constexpr int kWindowId = 10036;
  // UISkillDescribeWnd::m_skillId while it shows the talent `tree`, `index`: below every skill id, so the skill
  // window never takes it for the description of one of its skills.
  constexpr int kDescribeBase = -1000;

  constexpr lang::Text kTitle = L10N("Talentos", "Talents");
  // The menu button's tooltip with the window's key, as UIMenuIcon::OnMouseMove words a stock button's.
  constexpr const char* kTooltipWithKey = "%s (%s)";
  constexpr const char* kMenuBitmap = "talenttree\\menu.bmp";
  constexpr const char* kMenuPressedBitmap = "talenttree\\menu_press.bmp";
  constexpr lang::Text kTitleOfLine = L10N("%s - %s", "%s - %s");
  constexpr lang::Text kTitleOfPreview = L10N("%s - %s (prévia)", "%s - %s (preview)");
  // Why no tree is drawn, by talents::State.
  constexpr lang::Text kNoState =
    L10N("O servidor não enviou os talentos deste personagem.", "The server has sent no talents for this character.");
  constexpr lang::Text kNoLine = L10N("Esta classe não tem talentos.", "This class has no talents.");
  constexpr lang::Text kUnknownLine =
    L10N("Este jogo não tem as árvores de talentos desta classe.", "This game has no talent trees for this class.");
  // The preview's lines, TalentData.cpp's kLines.
  constexpr lang::Text kPreviewHint =
    L10N("Para ver as árvores de uma classe: %s knight ou %s priest.", "To look at a class's trees: %s knight or %s priest.");
  constexpr lang::Text kPreviewBar =
    L10N("Prévia: estes não são os talentos do seu personagem.", "Preview: these are not your character's talents.");
  constexpr lang::Text kPoints = L10N("Pontos de talento: %d", "Talent points: %d");
  constexpr lang::Text kPointsPlanned = L10N("(%d a aplicar)", "(%d to apply)");
  constexpr lang::Text kWaiting = L10N("(aguardando o servidor)", "(waiting for the server)");
  constexpr lang::Text kTooltip = L10N("%s (%d/%d)", "%s (%d/%d)");
  constexpr lang::Text kRank = L10N("Nível: %d / %d", "Rank: %d / %d");
  // In a preview, which has no rank to show.
  constexpr lang::Text kTooltipOfPreview = L10N("%s (máx. %d)", "%s (max. %d)");
  constexpr lang::Text kRankOfPreview = L10N("Nível máximo: %d", "Maximum rank: %d");
  constexpr lang::Text kRankPlanned = L10N("Nível: %d / %d  ^0000FF(+%d a aplicar)^000000", "Rank: %d / %d  ^0000FF(+%d to apply)^000000");
  constexpr lang::Text kNeedsRow = L10N("Requer %d pontos em %s.", "Requires %d points in %s.");
  constexpr lang::Text kNeedsTalent = L10N("Requer %s no nível %d.", "Requires %s at rank %d.");
  constexpr lang::Text kMaxRank = L10N("Nível máximo.", "Maximum rank.");
  constexpr lang::Text kNoPoints = L10N("Sem pontos de talento.", "No talent points left.");
  constexpr lang::Text kCanLearn = L10N("Clique com o botão esquerdo para aprender.", "Left-click to learn.");
  constexpr lang::Text kConfirm =
    L10N("Aplicar os pontos de talento? Isto não pode ser desfeito.", "Apply the talent points? This cannot be undone.");
  // The game's own callers pass "메시지" here, which only a Korean client can draw.
  constexpr lang::Text kConfirmCaption = L10N("Mensagem", "Message");
  // A refused Apply, in the chat window: kRefused with one of kRefusals, by the server's result (section 3.4 of its
  // doc/talent_system.md). A text with %s names the talent the server named.
  constexpr lang::Text kRefused = L10N("Talentos não aplicados: %s", "Talents not applied: %s");
  constexpr lang::Text kRefusals[] = {
    L10N("motivo %d.", "reason %d."),
    L10N("o sistema de talentos está desligado neste servidor.", "the talent system is switched off on this server."),
    L10N("sua classe não tem talentos.", "your class has no talents."),
    L10N("o servidor não entendeu o pedido.", "the server could not read the request."),
    L10N("o servidor não conhece o talento %s.", "the server does not know the talent %s."),
    L10N("%s foi enviado duas vezes.", "%s was sent twice."),
    L10N("%s é de outra classe.", "%s belongs to another class."),
    L10N("%s já está nesse nível ou acima.", "%s is already at that rank or above."),
    L10N("%s não chega a esse nível.", "%s does not go up to that rank."),
    L10N("%s requer mais pontos nas linhas acima.", "%s needs more points in the rows above it."),
    L10N("o talento que %s requer não está no nível máximo.", "the talent %s requires is not at its maximum rank."),
    L10N("pontos de talento insuficientes.", "not enough talent points."),
    L10N("o servidor ainda não carregou seus talentos, tente de novo em instantes.",
         "the server has not loaded your talents yet, try again shortly."),
  };
  constexpr int kRefusalCount = static_cast<int>(sizeof(kRefusals) / sizeof(kRefusals[0]));
  constexpr lang::Text kUnnamedTalent = L10N("talento %d", "talent %d");

  // Layout, in pixels of the window. The window's height adds the bottom bar's, read from its bitmap.
  constexpr int kTitleHeight = 17;
  constexpr int kMargin = 6;
  constexpr int kPanelWidth = 208;
  constexpr int kPanelGap = 6;
  constexpr int kPanelTop = kTitleHeight + 5;
  constexpr int kHeaderHeight = 30;
  constexpr int kCellWidth = 48;
  constexpr int kCellHeight = 54;
  constexpr int kIcon = 24;
  // The rank under an icon: where its text starts and where an arrow down from the icon may start.
  constexpr int kRankTop = kIcon + 3;
  constexpr int kRankBottom = kRankTop + 13;
  constexpr int kGridLeft = (kPanelWidth - talents::kColumns * kCellWidth) / 2;
  constexpr int kGridTop = kHeaderHeight + 8;
  constexpr int kPanelHeight = kGridTop + talents::kRows * kCellHeight + 2;
  constexpr int kContentBottom = kPanelTop + kPanelHeight + 5;
  constexpr int kWidth = 2 * kMargin + talents::kTreeCount * kPanelWidth + (talents::kTreeCount - 1) * kPanelGap;
  constexpr int kArtTop = kPanelTop + kHeaderHeight;
  constexpr int kArtHeight = kPanelHeight - kHeaderHeight;
  constexpr int kDefaultBarHeight = 32;
  // UINewSkillListWnd::Paint's bottom bar.
  constexpr const char* kBarLeft = "유저인터페이스\\basic_interface\\skill_botbar_left.bmp";
  constexpr const char* kBarMiddle = "유저인터페이스\\basic_interface\\skill_botbar_mid.bmp";
  constexpr const char* kBarRight = "유저인터페이스\\basic_interface\\skill_botbar_right.bmp";

  // The window's surface takes colours as GDI does (red in the low byte); 0xFFFF00FF is its transparent colour.
  constexpr std::uint32_t Rgb(int red, int green, int blue) {
    return static_cast<std::uint32_t>(red | (green << 8) | (blue << 16));
  }
  constexpr std::uint32_t kTransparent = 0xFFFF00FF;
  constexpr std::uint32_t kBody = Rgb(255, 255, 255);
  constexpr std::uint32_t kFrame = Rgb(165, 165, 165);
  constexpr std::uint32_t kWhite = Rgb(255, 255, 255);
  constexpr std::uint32_t kShadow = Rgb(0, 0, 0);
  constexpr std::uint32_t kGold = Rgb(255, 204, 0);
  constexpr std::uint32_t kGreen = Rgb(64, 224, 64);
  constexpr std::uint32_t kLocked = Rgb(120, 120, 120);
  constexpr std::uint32_t kLockedText = Rgb(175, 175, 175);
  constexpr std::uint32_t kPlannedText = Rgb(255, 120, 120);
  constexpr std::uint32_t kBarText = Rgb(0, 0, 0);
  constexpr std::uint32_t kBarPlanned = Rgb(0, 0, 255);
  // UINewSkillListWnd::DrawSkillTree's boxes, as it passes them: around the skill under the cursor and the skills it
  // requires, and around a skill with a planned level.
  constexpr std::uint32_t kHighlightFill = 0xCCC0FF;
  constexpr std::uint32_t kHighlightEdge = 0xC1B6FF;
  constexpr std::uint32_t kPlannedFill = 0xF0C4AF;

  // CBitmapRes::CreateAuxiliary's grey copy of a bitmap, the one the skill window draws for a skill not learned.
  constexpr int kGreyIcon = 1;

  std::string g_command;
  bool g_reopen;
  void (*g_log)(const char* format, ...);
  // Singleton<CUIRegisterMgr>::GetInstance of the exe: the header's inline copy would need the exe's s_instance,
  // which is not among the globals plugins link against.
  CUIRegisterMgr* (*g_registerMgr)();

  // The DefaultKey setting as the game holds a hotkey: a virtual key and VK_MENU, VK_CONTROL, VK_SHIFT or 0; no key
  // is 0, 0.
  int g_defaultKey;
  int g_defaultModifier;
  // The talent entry's index in the Interface tab's hotkeys (HOTKEY_2), -1 until it is added.
  int g_hotkey = -1;
  // The Interface tab's rows in the key settings, as indexes, while they are not the game's own; empty otherwise.
  std::vector<int> g_rows;

  void (CUIRegisterMgr::*g_load)();
  int (CSession::*g_getTalkType)(const char*, int*, std::string*);
  UIWindow* (UIWindowMgr::*g_ensureWindow)(int);
  void (CSession::*g_loadLuaDataFiles)();
  int (CSession::*g_hotkeyCount)(int) const;
  int (CSession::*g_hotkeyIndex)(int, int) const;
  bool (UIWindowMgr::*g_processShortcutKey)(int);

  int PanelX(int tree) {
    return kMargin + tree * (kPanelWidth + kPanelGap);
  }

  int IconX(int tree, const talents::Talent& talent) {
    return PanelX(tree) + kGridLeft + talent.column * kCellWidth + (kCellWidth - kIcon) / 2;
  }

  int IconY(const talents::Talent& talent) {
    return kPanelTop + kGridTop + talent.row * kCellHeight + 4;
  }

  CBitmapRes* LoadBitmap(const char* name) {
    return static_cast<CBitmapRes*>(ResourceMgr::Instance().Load(Resolve(name)));
  }

  // The game's description window while it shows a talent, or nullptr.
  UISkillDescribeWnd* TalentDescription() {
    UISkillDescribeWnd* describe = static_cast<UISkillDescribeWnd*>(g_windowMgr.LookupWindow(WID_SKILLDESCRIBEWND));
    return describe != nullptr && describe->m_skillId <= kDescribeBase ? describe : nullptr;
  }

  void AppendLine(UITextViewer* viewer, const std::string& line) {
    std::string text = g_serverLanguage->Prefix(true) + line;
    viewer->SendMsg(nullptr, UM_SETTEXT, reinterpret_cast<std::intptr_t>(text.data()), 0, 1, 1);
  }

  // Adds `text` to a viewer, in `color` (a ^RRGGBB code) or the viewer's own colour, broken between words. The viewer
  // breaks a line that is too wide where it fills up, in the middle of a word (UIWindow::WrapPixelText adds up
  // character widths), and leaves a line it finds narrow enough whole. So the text is cut here at its spaces, each
  // line as long as that same function still takes as one: with the width UITextViewer::AppendText gives it for a
  // line added as AppendLine adds it. A single word wider than a line is left to the viewer.
  void AppendText(UITextViewer* viewer, const std::string& text, const char* color = nullptr) {
    const std::string open = color != nullptr ? color : "";
    const std::string close = color != nullptr ? "^000000" : "";
    const int width = viewer->geometry.width - (viewer->verticalBar->geometry.width + 2) - 4;
    const auto fits = [&](const std::string& line) {
      std::vector<std::string> rows;
      viewer->WrapPixelText((g_serverLanguage->Prefix(true) + open + line + close).c_str(), rows, width);
      return rows.size() <= 1;
    };
    std::string line;
    for (std::size_t begin = 0; begin < text.size();) {
      const std::size_t end = std::min(text.find(' ', begin), text.size());
      const std::string word = text.substr(begin, end - begin);
      begin = end + 1;
      if (word.empty()) {
        continue;
      }
      if (line.empty() || fits(line + " " + word)) {
        line += line.empty() ? word : " " + word;
      } else {
        AppendLine(viewer, open + line + close);
        line = word;
      }
    }
    if (!line.empty()) {
      AppendLine(viewer, open + line + close);
    }
  }

  // What UISkillDescribeWnd::SendMsg(UM_SKILLDESCRIBE) does for a skill, with a talent's text: the name and rank in
  // the two header lines, the rest below, and the window as tall as its lines.
  void FillDescription(UISkillDescribeWnd* describe, int tree, int index) {
    const talents::Tree& list = talents::GetTree(tree);
    const talents::Talent& talent = list.talents[index];
    const int rank = talents::Rank(tree, index);
    const int planned = talents::Planned(tree, index);
    char text[256];

    describe->m_closeButton->Move(-100, -100);
    if (g_windowMgr.LookupWindow(WID_SKILLDELAYINFO)) {
      g_windowMgr.CloseWindow(WID_SKILLDELAYINFO);
    }
    describe->skillName = describe->descriptionText = lang::Get(talent.name);
    describe->iconName.clear();
    describe->m_skillId = kDescribeBase - tree * 100 - index;
    describe->m_delayButton->Enable(0);
    describe->m_text->Clear();
    describe->m_viewer->Clear();

    AppendText(describe->m_text, lang::Get(talent.name));
    if (talents::GetState() == talents::State::Preview) {
      std::snprintf(text, sizeof(text), lang::Get(kRankOfPreview), talent.maxRank);
    } else if (planned > 0) {
      std::snprintf(text, sizeof(text), lang::Get(kRankPlanned), rank, talent.maxRank, planned);
    } else {
      std::snprintf(text, sizeof(text), lang::Get(kRank), rank, talent.maxRank);
    }
    AppendText(describe->m_text, text);

    AppendText(describe->m_viewer, lang::Get(talent.description));
    AppendLine(describe->m_viewer, " ");
    const talents::Blocked blocked = talents::LearnBlocked(tree, index);
    if (talent.row > 0) {
      std::snprintf(text, sizeof(text), lang::Get(kNeedsRow), talent.row * talents::kPointsPerRow, lang::Get(list.name));
      AppendText(describe->m_viewer, text, blocked == talents::Blocked::Row ? "^FF0000" : "^777777");
    }
    if (talent.prerequisite >= 0) {
      const talents::Talent& required = list.talents[talent.prerequisite];
      std::snprintf(text, sizeof(text), lang::Get(kNeedsTalent), lang::Get(required.name), required.maxRank);
      const bool met = blocked == talents::Blocked::Preview || talents::Rank(tree, talent.prerequisite) >= required.maxRank;
      AppendText(describe->m_viewer, text, met ? "^777777" : "^FF0000");
    }
    if (blocked == talents::Blocked::MaxRank) {
      AppendText(describe->m_viewer, lang::Get(kMaxRank), "^996600");
    } else if (blocked == talents::Blocked::NoPoints) {
      AppendText(describe->m_viewer, lang::Get(kNoPoints), "^FF0000");
    } else if (blocked == talents::Blocked::No) {
      AppendText(describe->m_viewer, lang::Get(kCanLearn), "^008800");
    }

    int height = 18 * static_cast<int>(describe->m_text->lines.size());
    describe->m_text->Resize(describe->m_text->geometry.width, height);
    describe->m_viewer->Move(describe->m_viewer->geometry.x, describe->m_text->geometry.height + describe->m_text->geometry.y);
    int viewerHeight = 18 * static_cast<int>(describe->m_viewer->lines.size()) + 4;
    height += viewerHeight;
    if (height > g_renderer->viewport.height - 50) {
      height = g_renderer->viewport.height - 50;
      viewerHeight = height - describe->m_text->geometry.height;
    }
    describe->m_viewer->Resize(describe->m_viewer->geometry.width, viewerHeight);
    describe->Resize(describe->geometry.width, height + 6);
    describe->Invalidate();
    g_windowMgr.Promote(describe);
  }

  void CloseTalentDescription() {
    if (TalentDescription() != nullptr) {
      g_windowMgr.CloseWindow(WID_SKILLDESCRIBEWND);
    }
  }

  class TalentWnd : public CUIFrameWnd {
  public:
    TalentWnd() : m_hoverTree(-1), m_hoverTalent(-1), m_tipKey(-1), m_barHeight(kDefaultBarHeight), m_apply(nullptr), m_reset(nullptr) {}

    // A preview lasts as long as the window that shows it: the next one opened shows the character's talents.
    ~TalentWnd() override {
      talents::EndPreview();
    }

    // Called by CUIRegisterMgr::Create right after the constructor and SetId.
    void Initialize() override {
      // The names are rodecomp's; what Create and ~CUIFrameWnd do with the two flags is restore and remember the
      // window's position (the first) and its size (the second).
      this->m_ownsBackgroundColor = true;
      this->m_ownsBorderColor = false;
      this->m_resolveSkin = false;
      if (const CBitmapRes* bar = LoadBitmap(kBarMiddle)) {
        this->m_barHeight = bar->image.height;
      }
      const int height = kContentBottom + this->m_barHeight;
      this->Resize(kWidth, height);
      this->Move(std::max(0, (g_renderer->viewport.width - kWidth) / 2), std::max(0, (g_renderer->viewport.height - height) / 2));
      this->OnCreate(kWidth, height);
      this->OnInit();
    }

    void OnCreate(int width, int height) override {
      this->AddCloseButton("", 0);
      this->m_apply = this->AddPlanButton("btn_apply", ID_APPLY);
      this->m_reset = this->AddPlanButton("btn_reset", ID_RESET);
      int right = width - 10;
      for (UIBitmapButton* button : {this->m_reset, this->m_apply}) {
        right -= button->BitmapWidth();
        button->Move(right, height - this->m_barHeight + (this->m_barHeight - button->BitmapHeight()) / 2);
        right -= 4;
      }
      this->Refresh();
    }

    // UIWindowMgr calls this before it deletes a window. CloseWindow has taken the window out of
    // UIWindowMgr::windows by then; ClearMapWindows (a map change) has not.
    void StoreInfo() override {
      const auto entry = g_windowMgr.windows.find(static_cast<WindowId>(kWindowId));
      g_reopen = entry != g_windowMgr.windows.end() && entry->second == this;
    }

    void Paint() override {
      const int bodyHeight = this->geometry.height - kTitleHeight - this->m_barHeight;
      this->ClearSurface(kTransparent);
      this->FillRegion(0, kTitleHeight, kWidth, bodyHeight, kBody);
      this->FillRegion(0, kTitleHeight, 1, bodyHeight, kFrame);
      this->FillRegion(kWidth - 1, kTitleHeight, 1, bodyHeight, kFrame);
      char text[160];
      const talents::State state = talents::GetState();
      if (!talents::HasTrees()) {
        this->DrawTitleBar(true, lang::Get(kTitle), 0);
        const int middle = kTitleHeight + bodyHeight / 2;
        this->DrawCentred(middle - 18, lang::Get(state == talents::State::NoLine        ? kNoLine
                                                 : state == talents::State::UnknownLine ? kUnknownLine
                                                                                        : kNoState));
        std::snprintf(text, sizeof(text), lang::Get(kPreviewHint), g_command.c_str(), g_command.c_str());
        this->DrawCentred(middle + 6, text);
        this->DrawBar();
        return;
      }
      const bool preview = state == talents::State::Preview;
      std::snprintf(text, sizeof(text), lang::Get(preview ? kTitleOfPreview : kTitleOfLine), lang::Get(kTitle),
                    lang::Get(talents::LineName()));
      this->DrawTitleBar(true, text, 0);
      for (int tree = 0; tree < talents::kTreeCount; ++tree) {
        this->DrawPanel(tree);
      }

      this->DrawBar();
      const int textY = this->geometry.height - this->m_barHeight + (this->m_barHeight - 12) / 2;
      if (preview) {
        this->DrawTextAt(10, textY, lang::Get(kPreviewBar), 0, 0, 12, kBarText, 0, 0);
        return;
      }
      std::snprintf(text, sizeof(text), lang::Get(kPoints), talents::PointsLeft());
      this->DrawTextAt(10, textY, text, 0, 0, 12, kBarText, 0, 0);
      const int planned = talents::PlannedPoints();
      if (planned > 0 || talents::Waiting()) {
        const int x = 10 + this->TextWidth(text, 0, 0, 12, 0, 0) + 8;
        if (talents::Waiting()) {
          std::snprintf(text, sizeof(text), "%s", lang::Get(kWaiting));
        } else {
          std::snprintf(text, sizeof(text), lang::Get(kPointsPlanned), planned);
        }
        this->DrawTextAt(x, textY, text, 0, 0, 12, kBarPlanned, 0, 0);
      }
    }

    void OnLBtnDown(int x, int y) override {
      if (!this->Learn(x, y)) {
        this->UIFrameWnd::OnLBtnDown(x, y);
      }
    }

    // The second click of a quick pair arrives as a double click only.
    void OnLBtnDblClk(int x, int y) override {
      this->Learn(x, y);
    }

    // As UINewSkillListWnd::OnRBtnUp: the description of the talent under the cursor, or none if it is the one shown.
    void OnRBtnUp(int x, int y) override {
      int tree;
      int index;
      if (!this->TalentAt(x, y, tree, index)) {
        return;
      }
      const UISkillDescribeWnd* shown = TalentDescription();
      if (shown != nullptr && shown->m_skillId == kDescribeBase - tree * 100 - index) {
        g_windowMgr.CloseWindow(WID_SKILLDESCRIBEWND);
        return;
      }
      UIWindow* window = g_windowMgr.EnsureWindow(WID_SKILLDESCRIBEWND);
      if (window == nullptr) {
        return;
      }
      FillDescription(static_cast<UISkillDescribeWnd*>(window), tree, index);

      int originX = 0;
      int originY = 0;
      this->ToScreen(originX, originY);
      int left = x + originX + 24;
      const int bottom = y + originY;
      if (left + window->geometry.width > g_renderer->viewport.width) {
        left -= window->geometry.width + 48;
      }
      int top = bottom + window->geometry.height > g_renderer->viewport.height ? bottom - window->geometry.height : bottom;
      if (top < 0) {
        top = 0;
      }
      window->Move(left, top);
      g_windowMgr.ShowWindowById(WID_SKILLDESCRIBEWND, 1);
    }

    void OnMouseMove(int x, int y) override {
      this->UIFrameWnd::OnMouseMove(x, y);
      if (g_windowMgr.Capture() != this) {
        this->Hover(x, y);
      }
    }

    void OnMouseHover(int x, int y) override {
      if (g_windowMgr.Capture() == this) {
        return;
      }
      this->Hover(x, y);
      if (this->m_hoverTalent >= 0) {
        this->ShowNameTooltip(x, y);
      }
    }

    void OnMouseLeave() override {
      this->SetHover(-1, -1);
      this->m_tipKey = -1;
    }

    int SendMsg(UIWindow* sender, int message, std::intptr_t a, std::intptr_t b, std::intptr_t c, std::intptr_t d) override {
      if (message != UM_COMMAND) {
        return this->UIFrameWnd::SendMsg(sender, message, a, b, c, d);
      }
      switch (a) {
      case ID_CLOSE:
        CloseTalentDescription();
        g_windowMgr.CloseWindow(kWindowId);
        break;
      case ID_APPLY:
        // The plan may be gone when the player answers: a state from the server drops it.
        if (talents::PlannedPoints() > 0 && !talents::Waiting() &&
            g_windowMgr.Confirm(lang::Get(kConfirm), 2, false, false, 0, lang::Get(kConfirmCaption), 280, 120, 0) == ID_YES &&
            net::Apply()) {
          this->Refresh();
        }
        break;
      case ID_RESET:
        if (talents::DiscardPlan()) {
          this->Refresh();
        }
        break;
      }
      return 0;
    }

    // After the points changed: the window, its two buttons (for a plan the server is not answering yet), and the
    // description if it shows a talent.
    void Refresh() {
      const unsigned char disabled = talents::PlannedPoints() == 0 || talents::Waiting();
      for (UIBitmapButton* button : {this->m_apply, this->m_reset}) {
        if (button != nullptr) {
          button->SetDisabled(disabled);
          button->Invalidate();
        }
      }
      if (UISkillDescribeWnd* describe = TalentDescription()) {
        const int key = kDescribeBase - describe->m_skillId;
        FillDescription(describe, key / 100, key % 100);
      }
      this->m_tipKey = -1;
      this->Invalidate();
    }

    // After the trees shown changed: a description, the hover and the tooltip are of a talent of the trees before.
    void TreesChanged() {
      CloseTalentDescription();
      this->m_hoverTree = -1;
      this->m_hoverTalent = -1;
      this->Refresh();
    }

  private:
    UIBitmapButton* AddPlanButton(const char* name, int id) {
      const std::string path = std::string("유저인터페이스\\") + name;
      UIBitmapButton* button = new UIBitmapButton();
      button->SetBitmap((path + ".bmp").c_str(), 0, 0);
      button->SetBitmap((path + "_a.bmp").c_str(), 1, 0);
      button->SetBitmap((path + "_b.bmp").c_str(), 2, 0);
      button->SetSize(button->BitmapWidth(), button->BitmapHeight());
      button->SetId(id);
      this->AddChild(button);
      return button;
    }

    bool TalentAt(int x, int y, int& tree, int& index) const {
      for (tree = 0; talents::HasTrees() && tree < talents::kTreeCount; ++tree) {
        const talents::Tree& list = talents::GetTree(tree);
        for (index = 0; index < list.count; ++index) {
          const int left = IconX(tree, list.talents[index]) - 2;
          const int top = IconY(list.talents[index]) - 2;
          if (x >= left && x < left + kIcon + 4 && y >= top && y < top + kIcon + 4) {
            return true;
          }
        }
      }
      tree = -1;
      index = -1;
      return false;
    }

    void Hover(int x, int y) {
      int tree;
      int index;
      this->TalentAt(x, y, tree, index);
      this->SetHover(tree, index);
    }

    void SetHover(int tree, int index) {
      if (this->m_hoverTree != tree || this->m_hoverTalent != index) {
        this->m_hoverTree = tree;
        this->m_hoverTalent = index;
        this->Invalidate();
      }
    }

    // True when the click was on a talent (whether or not a rank could be planned).
    bool Learn(int x, int y) {
      int tree;
      int index;
      if (!this->TalentAt(x, y, tree, index)) {
        return false;
      }
      if (talents::Plan(tree, index)) {
        this->Refresh();
      }
      return true;
    }

    void DrawCentred(int y, const char* text) {
      this->DrawTextAt((kWidth - this->TextWidth(text, 0, 0, 12, 0, 0)) / 2, y, text, 0, 0, 12, kBarText, 0, 0);
    }

    // "Name (rank/max)" next to the cursor, as the skill window shows a skill's name. CMode::ShowTooltip rebuilds
    // its balloon on every call and CMode::ExpireTooltip removes it 100 ms after the last one, so while the same
    // talent stays under a resting cursor only the balloon's time is renewed.
    void ShowNameTooltip(int x, int y) {
      CMode* mode = g_modeMgr.currentMode;
      if (mode == nullptr) {
        return;
      }
      const int rank = talents::Rank(this->m_hoverTree, this->m_hoverTalent);
      const int key = (this->m_hoverTree << 16) | (this->m_hoverTalent << 8) | rank;
      if (mode->tooltip != nullptr && key == this->m_tipKey) {
        mode->tooltipTick = timeGetTime();
        return;
      }
      const talents::Talent& talent = talents::GetTree(this->m_hoverTree).talents[this->m_hoverTalent];
      char text[160];
      if (talents::GetState() == talents::State::Preview) {
        std::snprintf(text, sizeof(text), lang::Get(kTooltipOfPreview), lang::Get(talent.name), talent.maxRank);
      } else {
        std::snprintf(text, sizeof(text), lang::Get(kTooltip), lang::Get(talent.name), rank, talent.maxRank);
      }
      int screenX = x - 10;
      int screenY = y - 20;
      this->ToScreen(screenX, screenY);
      mode->ShowTooltip(text, screenX, screenY, 0xFFFFFF, 0, 0);
      this->m_tipKey = key;
    }

    // An icon: a 24x24 texture, drawn as the skill window draws a skill's (transparent where it is magenta, and in
    // the grey copy while the talent cannot be learned). One the client does not have, or a larger one, is logged
    // once and left out from then on.
    void DrawIcon(const char* name, int x, int y, bool grey) {
      static std::set<std::string> missing;
      if (name == nullptr || missing.find(name) != missing.end()) {
        return;
      }
      CBitmapRes* bitmap = ResourceMgr::Instance().Exists(name) ? LoadBitmap(name) : nullptr;
      if (bitmap == nullptr || bitmap->image.width > kIcon || bitmap->image.height > kIcon) {
        missing.insert(name);
        g_log("%s: no usable icon texture/%s (a bitmap of at most %dx%d) in the data folder or a GRF, left out", kName, name, kIcon,
              kIcon);
      } else if (grey) {
        this->DrawAuxiliary(kGreyIcon, x, y, bitmap, 1, true);
      } else {
        this->DrawBitmap(x, y, bitmap, 1);
      }
    }

    void DrawArrow(int tree, const talents::Talent& from, const talents::Talent& to, std::uint32_t color) {
      const int fromX = IconX(tree, from);
      const int fromY = IconY(from);
      const int toX = IconX(tree, to);
      const int toY = IconY(to);
      if (from.column == to.column) {
        const int centre = fromX + kIcon / 2;
        const int start = fromY + kRankBottom;
        const int head = toY - 9;
        this->FillRegion(centre - 1, start, 2, head - start, color);
        this->FillTriangleRegion(centre - 5, head, centre + 5, head, centre, head + 6, color);
      } else if (toX > fromX) {
        const int centre = fromY + kIcon / 2;
        const int start = fromX + kIcon + 3;
        const int head = toX - 9;
        this->FillRegion(start, centre - 1, head - start, 2, color);
        this->FillTriangleRegion(head, centre - 5, head, centre + 5, head + 6, centre, color);
      } else {
        const int centre = fromY + kIcon / 2;
        const int head = toX + kIcon + 9;
        this->FillRegion(head, centre - 1, fromX - 3 - head, 2, color);
        this->FillTriangleRegion(head, centre - 5, head, centre + 5, head - 6, centre, color);
      }
    }

    void DrawTalent(int tree, int index) {
      const talents::Tree& list = talents::GetTree(tree);
      const talents::Talent& talent = list.talents[index];
      const int x = IconX(tree, talent);
      const int y = IconY(talent);
      const int rank = talents::Rank(tree, index);
      const int planned = talents::Planned(tree, index);
      const talents::Blocked blocked = talents::LearnBlocked(tree, index);

      const bool hovered = this->m_hoverTree == tree && this->m_hoverTalent >= 0 &&
                           (this->m_hoverTalent == index || list.talents[this->m_hoverTalent].prerequisite == index);
      std::uint32_t textColor = kLockedText;
      if (blocked == talents::Blocked::Preview) {
        textColor = kWhite;
      } else if (blocked == talents::Blocked::No) {
        textColor = kGreen;
      } else if (rank > 0) {
        textColor = rank >= talent.maxRank ? kGold : kWhite;
      }

      std::uint32_t box = 0;
      if (hovered) {
        box = kHighlightEdge;
      } else if (planned > 0) {
        box = kPlannedFill;
      } else if (blocked == talents::Blocked::No) {
        box = kGreen;
      } else if (rank > 0) {
        box = kGold;
      }
      if (box != 0) {
        this->FillRegion(x - 1, y - 1, kIcon + 2, kIcon + 2, hovered ? kHighlightFill : box);
        this->DrawRoundedOutline(x - 2, y - 2, kIcon + 4, kIcon + 4, box);
      }
      this->DrawIcon(talent.icon, x, y, rank == 0 && blocked != talents::Blocked::No && blocked != talents::Blocked::Preview);

      // A preview has no rank to show, only how many a talent has.
      char text[16];
      if (blocked == talents::Blocked::Preview) {
        std::snprintf(text, sizeof(text), "%d", talent.maxRank);
      } else {
        std::snprintf(text, sizeof(text), "%d/%d", rank, talent.maxRank);
      }
      this->DrawShadowedText(x + (kIcon - this->TextWidth(text, 0, 0, 12, 0, 0)) / 2, y + kRankTop, text, 0, textColor, kShadow, 0, 12, 0);
      if (planned > 0) {
        std::snprintf(text, sizeof(text), "+%d", planned);
        this->DrawShadowedText(x + kIcon + 4, y - 2, text, 0, kPlannedText, kShadow, 0, 12, 0);
      }
    }

    // The skill window's bottom bar across the window, or a plain one if the client lacks its bitmaps.
    void DrawBar() {
      const int height = this->geometry.height;
      CBitmapRes* left = LoadBitmap(kBarLeft);
      CBitmapRes* middle = LoadBitmap(kBarMiddle);
      CBitmapRes* right = LoadBitmap(kBarRight);
      if (left == nullptr || middle == nullptr || right == nullptr || middle->image.width <= 0) {
        this->FillRegion(0, height - this->m_barHeight, kWidth, this->m_barHeight, Rgb(231, 231, 231));
        this->DrawRectOutline(0, height - this->m_barHeight, kWidth, this->m_barHeight, kFrame);
        return;
      }
      for (int x = left->image.width; x + middle->image.width <= kWidth; x += middle->image.width) {
        this->DrawBitmap(x, height - middle->image.height, middle, 0);
      }
      this->DrawBitmap(0, height - left->image.height, left, 0);
      this->DrawBitmap(kWidth - right->image.width, height - right->image.height, right, 0);
    }

    // A tree's background picture, or nullptr: the tree names none, the client has no such texture, or it is larger
    // than the panel (a bitmap is copied whole).
    CBitmapRes* LoadArt(const char* name) {
      static std::set<std::string> missing;
      if (name == nullptr || missing.find(name) != missing.end()) {
        return nullptr;
      }
      CBitmapRes* art = ResourceMgr::Instance().Exists(name) ? LoadBitmap(name) : nullptr;
      if (art == nullptr) {
        missing.insert(name);
        g_log("%s: no background texture/%s in the data folder or a GRF, drawing a plain panel", kName, name);
      } else if (art->image.width > kPanelWidth || art->image.height > kArtHeight) {
        missing.insert(name);
        g_log("%s: background %s is %dx%d, larger than the panel's %dx%d, drawing a plain panel", kName, name, art->image.width,
              art->image.height, kPanelWidth, kArtHeight);
        art = nullptr;
      }
      return art;
    }

    void DrawPanel(int tree) {
      const talents::Tree& list = talents::GetTree(tree);
      const int x = PanelX(tree);
      const talents::Tint& tint = list.tint;
      for (int line = 0; line < kPanelHeight; line += 2) {
        int channel[3];
        for (int index = 0; index < 3; ++index) {
          channel[index] = tint.top[index] + (tint.bottom[index] - tint.top[index]) * line / (kPanelHeight - 1);
        }
        this->FillRegion(x, kPanelTop + line, kPanelWidth, std::min(2, kPanelHeight - line), Rgb(channel[0], channel[1], channel[2]));
      }
      if (CBitmapRes* art = this->LoadArt(list.background)) {
        this->DrawBitmap(x, kArtTop, art, 0);
      }
      const std::uint32_t edge = Rgb(tint.bottom[0], tint.bottom[1], tint.bottom[2]);
      this->FillRegion(x, kPanelTop, kPanelWidth, kHeaderHeight, Rgb(tint.top[0] / 2, tint.top[1] / 2, tint.top[2] / 2));
      this->FillRegion(x, kPanelTop + kHeaderHeight, kPanelWidth, 1, edge);
      this->DrawRectOutline(x, kPanelTop, kPanelWidth, kPanelHeight, edge);

      this->DrawIcon(list.icon, x + 5, kPanelTop + 3, false);
      this->DrawTextAt(x + 36, kPanelTop + 9, lang::Get(list.name), 0, 0, 12, kWhite, 1, 0);
      if (talents::GetState() == talents::State::Trees) {
        char text[32];
        std::snprintf(text, sizeof(text), "%d / %d", talents::PointsIn(tree), talents::TotalPoints());
        this->DrawTextAt(x + kPanelWidth - 8 - this->TextWidth(text, 0, 0, 12, 0, 0), kPanelTop + 9, text, 0, 0, 12, kWhite, 0, 0);
      }

      for (int index = 0; index < list.count; ++index) {
        const int prerequisite = list.talents[index].prerequisite;
        if (prerequisite >= 0) {
          const bool met = talents::GetState() == talents::State::Preview ||
                           talents::Rank(tree, prerequisite) >= list.talents[prerequisite].maxRank;
          this->DrawArrow(tree, list.talents[prerequisite], list.talents[index], met ? kGold : kLocked);
        }
      }
      for (int index = 0; index < list.count; ++index) {
        this->DrawTalent(tree, index);
      }
    }

    int m_hoverTree;
    int m_hoverTalent;
    int m_tipKey;
    int m_barHeight;
    UIBitmapButton* m_apply;
    UIBitmapButton* m_reset;
  };

  CUIFrameWnd* CreateTalentWnd() {
    return new TalentWnd();
  }

  CUIRegisterMgr* Registry() {
    CUIRegisterMgr* registry = g_registerMgr();
    if (!registry->IsRegistered(kWindowId)) {
      registry->Register(kWindowId, CreateTalentWnd);
      g_log("%s: window registered on first use (CUIRegisterMgr::Load did not come through the hook): its position of the last session is "
            "not restored",
            kName);
    }
    return registry;
  }

  void ToggleWindow() {
    Registry();
    if (g_windowMgr.LookupWindow(static_cast<WindowId>(kWindowId)) != nullptr) {
      CloseTalentDescription();
    }
    if (!g_windowMgr.CloseWindow(kWindowId)) {
      g_windowMgr.EnsureWindow(kWindowId);
    }
  }

  // The open talent window, after the trees shown changed.
  void TreesChanged() {
    if (UIWindow* window = g_windowMgr.LookupWindow(static_cast<WindowId>(kWindowId))) {
      static_cast<TalentWnd*>(window)->TreesChanged();
    }
  }

  // After the command chose a line to preview: its trees, in the window, opened if it was not.
  void ShowPreview() {
    Registry();
    if (g_windowMgr.LookupWindow(static_cast<WindowId>(kWindowId)) != nullptr) {
      TreesChanged();
    } else {
      g_windowMgr.EnsureWindow(kWindowId);
    }
  }

  // TalentNet.h's listener: the open window follows the server's state.
  void StateChanged(bool trees) {
    if (UIWindow* window = g_windowMgr.LookupWindow(static_cast<WindowId>(kWindowId))) {
      if (trees) {
        static_cast<TalentWnd*>(window)->TreesChanged();
      } else {
        static_cast<TalentWnd*>(window)->Refresh();
      }
    }
  }

  // TalentNet.h's listener: a line in the chat window says what the server refused.
  void ApplyRefused(int result, int talentId) {
    char name[96];
    if (const lang::Text* known = talents::NameOf(talentId)) {
      std::snprintf(name, sizeof(name), "%s", lang::Get(*known));
    } else {
      std::snprintf(name, sizeof(name), lang::Get(kUnnamedTalent), talentId);
    }
    char reason[192];
    if (result > 0 && result < kRefusalCount) {
      std::snprintf(reason, sizeof(reason), lang::Get(kRefusals[result]), name);
    } else {
      std::snprintf(reason, sizeof(reason), lang::Get(kRefusals[0]), result);
    }
    char text[256];
    std::snprintf(text, sizeof(text), lang::Get(kRefused), reason);
    g_windowMgr.SendNotice(UIM_PUSHINTOCHATHISTORY, reinterpret_cast<std::intptr_t>(text), 0x0000FF, 0, 0, 0);
  }

  // What follows the command, without the spaces at its end: nothing toggles the window, the name of a line shows
  // its trees as a preview. False for anything else, which is then the game's to answer.
  bool RunCommand(const std::string& argument) {
    if (argument.empty()) {
      ToggleWindow();
      return true;
    }
    if (argument[0] != ' ') {
      return false;
    }
    if (talents::Preview(argument.c_str() + argument.find_first_not_of(' '))) {
      ShowPreview();
      return true;
    }
    return false;
  }

  // The DefaultKey setting: a key alone or after "Alt+", "Ctrl+" or "Shift+"; nothing is no key. False for any
  // other text.
  bool ParseKey(const char* text, int& key, int& modifier) {
    struct Named {
      const char* name;
      int key;
    };
    static constexpr Named kModifiers[] = {{"Alt+", VK_MENU}, {"Ctrl+", VK_CONTROL}, {"Shift+", VK_SHIFT}};
    static constexpr Named kKeys[] = {{"Insert", VK_INSERT}, {"Delete", VK_DELETE}, {"Home", VK_HOME},
                                      {"End", VK_END},       {"PageUp", VK_PRIOR},  {"PageDown", VK_NEXT}};
    key = 0;
    modifier = 0;
    if (text[0] == '\0') {
      return true;
    }
    for (const Named& entry : kModifiers) {
      const std::size_t length = std::strlen(entry.name);
      if (_strnicmp(text, entry.name, length) == 0) {
        modifier = entry.key;
        text += length;
        break;
      }
    }
    if (text[0] != '\0' && text[1] == '\0' && std::isalnum(static_cast<unsigned char>(text[0]))) {
      key = std::toupper(static_cast<unsigned char>(text[0]));
      return true;
    }
    if (std::toupper(static_cast<unsigned char>(text[0])) == 'F') {
      char* end = nullptr;
      const long number = std::strtol(text + 1, &end, 10);
      if (end != text + 1 && *end == '\0' && number >= 1 && number <= 12) {
        key = VK_F1 + static_cast<int>(number) - 1;
        return true;
      }
    }
    for (const Named& entry : kKeys) {
      if (_stricmp(text, entry.name) == 0) {
        key = entry.key;
        return true;
      }
    }
    return false;
  }

  // The chunk CSession::LoadLuaDataFiles is followed by. Its arguments: the default key and modifier twice (as
  // numbers to compare with, and as the entry's fields, where no key is nil as in the game's own entries), the
  // row's text, and the talent window's id.
  constexpr const char* kAddHotkey = R"lua(
TALENTTREE_HOTKEY = -1
TALENTTREE_CLEARED = 0
if type(HOTKEY_2) == "table" and type(BEHAVIOR_TO_WINDOWID) == "table" then
  local index = 0
  while HOTKEY_2[index] ~= nil do
    index = index + 1
  end
  local key, modifier = %d, %d
  if key ~= 0 then
    for tab = 1, 4 do
      local entries = _G["HOTKEY_" .. tab]
      if type(entries) == "table" then
        for _, entry in pairs(entries) do
          if type(entry) == "table" and entry.KEY1 == key and (entry.KEY2 or 0) == modifier then
            entry.KEY1 = nil
            entry.KEY2 = nil
            TALENTTREE_CLEARED = TALENTTREE_CLEARED + 1
          end
        end
      end
    end
  end
  HOTKEY_2[index] = { KEY1 = %s, KEY2 = %s, EXE = "%s" }
  BEHAVIOR_TO_WINDOWID[%d] = index
  TALENTTREE_HOTKEY = index
end
)lua";

  // Adds the talent window's entry to the game's hotkeys, once they are loaded.
  void AddHotkey(CSession* session) {
    LuaScript* script = session->m_hotkeyScript;
    if (script == nullptr) {
      g_log("%s: the game loaded no hotkey script, the talent window has no key", kName);
      return;
    }
    char key[16] = "nil";
    char modifier[16] = "nil";
    if (g_defaultKey != 0) {
      std::snprintf(key, sizeof(key), "%d", g_defaultKey);
    }
    if (g_defaultModifier != 0) {
      std::snprintf(modifier, sizeof(modifier), "%d", g_defaultModifier);
    }
    char code[1536];
    const int length =
      std::snprintf(code, sizeof(code), kAddHotkey, g_defaultKey, g_defaultModifier, key, modifier, lang::Get(kTitle), kWindowId);
    if (length < 0 || length >= static_cast<int>(sizeof(code)) || !script->Execute(code, static_cast<std::size_t>(length))) {
      g_log("%s: the hotkey entry could not be added (the Lua chunk failed), the talent window has no key", kName);
      return;
    }
    g_hotkey = script->GlobalInteger("TALENTTREE_HOTKEY");
    if (g_hotkey < 0) {
      g_log("%s: the game's Lua Files\\HotKey has no HOTKEY_2 or BEHAVIOR_TO_WINDOWID table, the talent window has no key", kName);
      return;
    }

    // The rows: the game's that have a text (UIHotKeyWnd asks GetOriginalHotKeyInfo for it), then the entry.
    const int gameRows = (session->*g_hotkeyCount)(HOTKEY_TAB_INTERFACE);
    std::vector<int> rows;
    bool gameOwn = true;
    for (int row = 0; row < gameRows; ++row) {
      const int index = (session->*g_hotkeyIndex)(HOTKEY_TAB_INTERFACE, row);
      int unusedKey = 0;
      int unusedModifier = 0;
      const char* keyText = nullptr;
      const char* description = nullptr;
      if (index >= 0 &&
          script->Call("GetOriginalHotKeyInfo", "dd>ddss", HOTKEY_TAB_INTERFACE + 1, index, &unusedKey, &unusedModifier, &keyText,
                       &description) &&
          description != nullptr && description[0] != '\0') {
        rows.push_back(index);
      } else {
        gameOwn = false;
      }
    }
    if (std::find(rows.begin(), rows.end(), g_hotkey) == rows.end()) {
      rows.push_back(g_hotkey);
      gameOwn = false;
    }
    const int shown = static_cast<int>(rows.size());
    if (!gameOwn) {
      g_rows = std::move(rows);
    }
    g_log("%s: key settings row added (Interface tab, index %d), %d game default(s) on its key cleared; the tab has %d rows%s", kName,
          g_hotkey, script->GlobalInteger("TALENTTREE_CLEARED"), shown,
          gameOwn ? "" : ", listed by this plugin (the game hides that index, or lists an entry without a text)");
  }

  // The menu button's tooltip: the window's name and, when it has one, its key as the key settings name it.
  const char* MenuTooltip() {
    static std::string text;
    const char* key = nullptr;
    text = lang::Get(kTitle);
    if (g_hotkey >= 0 && g_session.m_hotkeyScript != nullptr &&
        g_session.m_hotkeyScript->Call("GetBeHaviorOfWindow", "d>s", kWindowId, &key) && key != nullptr && key[0] != '\0') {
      char withKey[96];
      std::snprintf(withKey, sizeof(withKey), kTooltipWithKey, lang::Get(kTitle), key);
      text = withKey;
    }
    return text.c_str();
  }

  struct LuaHook : CSession {
    void LoadLuaDataFilesDetour() {
      (this->*g_loadLuaDataFiles)();
      AddHotkey(this);
    }

    int HotkeyCountDetour(int tab) const {
      if (tab == HOTKEY_TAB_INTERFACE && !g_rows.empty()) {
        return static_cast<int>(g_rows.size());
      }
      return (this->*g_hotkeyCount)(tab);
    }

    int HotkeyIndexDetour(int tab, int row) const {
      if (tab == HOTKEY_TAB_INTERFACE && !g_rows.empty()) {
        return row >= 0 && row < static_cast<int>(g_rows.size()) ? g_rows[row] : -1;
      }
      return (this->*g_hotkeyIndex)(tab, row);
    }
  };

  struct KeyHook : UIWindowMgr {
    // What UIWindowMgr::ProcessShortcutKey asks before its switch runs a window's hotkey.
    bool AnswersHotkeys() {
      return g_replayAnimationScaling == 0 && g_modalFrameOptions.Get(5) <= 0 && this->privateAirplaneWnd == nullptr &&
             this->basicInfoWnd != nullptr &&
             (this->modalResponse != 0 ||
              (this->LookupWindow(WID_SELECTPACKAGEITEMBOX) == nullptr && this->LookupWindow(WID_WAITDBSAVEWND) == nullptr));
    }

    // The key pressed (keyCode with modifierKey, as UIWindowMgr::TranslateHotkey left them) is the talent entry's.
    bool IsTalentKey() {
      int key = 0;
      int modifier = 0;
      const char* keyText = nullptr;
      const char* description = nullptr;
      return g_session.m_hotkeyScript != nullptr &&
             g_session.m_hotkeyScript->Call("GetHotKey", "dd>ddss", HOTKEY_TAB_INTERFACE + 1, g_hotkey, &key, &modifier, &keyText,
                                            &description) &&
             key != 0 && key == this->keyCode && modifier == this->modifierKey;
    }

    bool ProcessShortcutKeyDetour(int action) {
      if (action == HOTKEY_ASSIGN_CHECK_CONFLICT && g_hotkey >= 0 && this->AnswersHotkeys() && this->IsTalentKey()) {
        ToggleWindow();
        return true;
      }
      return (this->*g_processShortcutKey)(action);
    }
  };

  struct RegisterHook : CUIRegisterMgr {
    void LoadDetour() {
      if (!this->IsRegistered(kWindowId)) {
        this->Register(kWindowId, CreateTalentWnd);
      }
      (this->*g_load)();
    }
  };

  struct SessionHook : CSession {
    int GetTalkTypeDetour(const char* text, int* talkType, std::string* parts) {
      if (text != nullptr && g_modeMgr.GetGameMode() != nullptr && _strnicmp(text, g_command.c_str(), g_command.size()) == 0) {
        std::string argument = text + g_command.size();
        argument.erase(argument.find_last_not_of(' ') + 1);
        if (RunCommand(argument)) {
          *talkType = -1;
          return -1;
        }
      }
      return (this->*g_getTalkType)(text, talkType, parts);
    }
  };

  struct WindowMgrHook : UIWindowMgr {
    UIWindow* EnsureWindowDetour(int id) {
      const bool entering = id == WID_BASICINFOWND && this->basicInfoWnd == nullptr;
      UIWindow* window = (this->*g_ensureWindow)(id);
      if (entering && window != nullptr && g_reopen) {
        g_reopen = false;
        this->EnsureWindow(kWindowId);
      }
      return window;
    }
  };
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  if (host->version < 6) {
    host->Log("%s: needs RoPluginHost API 6 for settings, found %u", kName, host->version);
    return false;
  }
  g_log = host->Log;
  g_command = host->SettingString(kName, "Command");
  if (g_command.size() < 2 || g_command[0] != '/') {
    host->Log("%s: Command must start with / and name a command, found \"%s\"", kName, g_command.c_str());
    return false;
  }
  const char* language = host->SettingString(kName, "Language");
  lang::Select(std::strcmp(language, "English") == 0 ? lang::kEnglish : lang::kPortuguese);
  g_registerMgr = reinterpret_cast<CUIRegisterMgr* (*)()>(host->Resolve("?GetInstance@?$Singleton@VCUIRegisterMgr@@@@SAPAVCUIRegisterMgr@@XZ"));
  if (g_registerMgr == nullptr) {
    host->Log("%s: the exe has no Singleton<CUIRegisterMgr>::GetInstance, the window cannot be registered", kName);
    return false;
  }
  const char* defaultKey = host->SettingString(kName, "DefaultKey");
  if (!ParseKey(defaultKey, g_defaultKey, g_defaultModifier)) {
    host->Log("%s: DefaultKey \"%s\" is no key (a letter, digit, F1 to F12, Insert, Delete, Home, End, PageUp or PageDown, alone or "
              "after Alt+, Ctrl+ or Shift+), the talent window starts without one",
              kName, defaultKey);
    defaultKey = "";
  }
  host->Log("%s: %s opens the talent window (window id %d), default key %s, texts in %s", kName, g_command.c_str(), kWindowId,
            defaultKey[0] != '\0' ? defaultKey : "none", language);
  if (!ro::Hook(host, &CUIRegisterMgr::Load, &RegisterHook::LoadDetour, g_load, kName) ||
      !ro::Hook(host, &CSession::GetTalkType, &SessionHook::GetTalkTypeDetour, g_getTalkType, kName) ||
      !ro::Hook(host, &UIWindowMgr::EnsureWindow, &WindowMgrHook::EnsureWindowDetour, g_ensureWindow, kName) ||
      !ro::Hook(host, &CSession::LoadLuaDataFiles, &LuaHook::LoadLuaDataFilesDetour, g_loadLuaDataFiles, kName) ||
      !ro::Hook(host, &CSession::HotkeyCount, &LuaHook::HotkeyCountDetour, g_hotkeyCount, kName) ||
      !ro::Hook(host, &CSession::HotkeyIndex, &LuaHook::HotkeyIndexDetour, g_hotkeyIndex, kName) ||
      !ro::Hook(host, &UIWindowMgr::ProcessShortcutKey, &KeyHook::ProcessShortcutKeyDetour, g_processShortcutKey, kName) ||
      !net::Install(host, {&StateChanged, &ApplyRefused})) {
    return false;
  }
  if (!host->SettingBool(kName, "MenuButton")) {
    host->Log("%s: MenuButton is off, no button in the menu", kName);
  } else if (!MenuButtons_Add(kMenuBitmap, kMenuPressedBitmap, &ToggleWindow, &MenuTooltip)) {
    host->Log("%s: MenuButtons did not take the menu button, the window opens with its key and %s only", kName, g_command.c_str());
  }
  return true;
}
