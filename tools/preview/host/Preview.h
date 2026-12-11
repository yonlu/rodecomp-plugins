// The preview host: what Preview.exe adds to the plugin's and the game's code (see tools/preview/preview.py).
#ifndef RODECOMP_PLUGINS_TOOLS_PREVIEW_HOST_PREVIEW_H
#define RODECOMP_PLUGINS_TOOLS_PREVIEW_HOST_PREVIEW_H

#include <cstring>
#include <string>
#include <vector>

struct RoHostApi;

namespace preview {
  struct Options {
    std::string plugin;
    // The plugin's source folder: its data folder is read before the client's, so art shows without copying it.
    std::string pluginDir;
    // build/preview: settings.txt, status.txt (the watcher's build state), and what the preview remembers.
    std::string stateDir;
    std::string shot;
    // A picture drawn under the windows in place of the plain backdrop: a 24 or 32-bit .bmp of the screen's size.
    std::string backdrop;
    std::vector<std::string> run;
    bool replace = false;
    int width = 1024;
    int height = 768;
    int job = 7;
  };
  extern Options g_options;

  // A function of the game that the preview has no code for was called: thrown by its generated stand-in
  // (stubs.cpp), caught where the preview handed control to the game, which then reports it and goes on.
  struct MissingGameCode {
    std::string name;
    std::string callers;
  };

  // Log.cpp: build/preview/preview.log, and the line shown under the game's screen.
  void Log(const char* format, ...);
  void LogV(const char* format, va_list arguments);
  const std::string& LastLine();
  bool LastLineIsError();
  void ClearProblem();
  void Report(const MissingGameCode& missing, const char* during);
  // From Started() on a missing game function is reported and the preview goes on; before (the static constructors
  // of the game's objects) there is nothing to go on with.
  void Started();
  bool HasStarted();
  std::string Undecorate(const char* decorated);
  std::string Callers(int skip);
  void* SymbolAddress(const char* decorated);

  // PluginHost.cpp: the plugin host's API (hooks, settings, log) for the plugins compiled into the preview.
  bool StartPlugins();
  // Puts `replacement` at the bottom of `target`'s hook chain, where the game's own code would run: the detours
  // plugins hook later call it as their original.
  // Hooks and stand-ins take effect when this is called (after the stand-ins, and after the plugins' RoPlugin_Init).
  void ApplyHooks();
  // `original` receives the game's own code (or the generated stand-in that reports it missing).
  bool StandInAt(void* target, const void* replacement, void** original);
  template <class Target, class Replacement>
  bool StandIn(Target target, Replacement replacement, Target* original = nullptr) {
    static_assert(sizeof(Target) == sizeof(void*) && sizeof(Replacement) == sizeof(void*), "plain member functions only");
    void* from;
    void* to;
    void* next = nullptr;
    std::memcpy(&from, &target, sizeof(from));
    const Target converted = static_cast<Target>(replacement);
    std::memcpy(&to, &converted, sizeof(to));
    if (!StandInAt(from, to, &next)) {
      return false;
    }
    if (original != nullptr) {
      std::memcpy(original, &next, sizeof(next));
    }
    return true;
  }

  // Game.cpp: the state the game is in when a window opens, and the game's side of a frame.
  bool StartGame();
  void RunChatLine(const char* text);
  void SetJob(int job);
  // A talent state as the server would send it to a Knight: the Swordman and Knight lines with some ranks, the
  // Crusader line locked.
  void SampleTalents();
  // What the server tells the boss mechanics' screen texts (cast bars, banners, the enrage countdown): 1 a cast,
  // 2 a cast that damage interrupts with a banner and the countdown, 3 that cast interrupted, 4 two casts of one
  // name at once (told as one row) with a third in its last moments and a banner, 5 the two going off.
  void SampleBoss(int step);
  // The FPS and ping window (Yufa/PerfHud) with sample numbers, in look `style`, with its graph or not.
  void SamplePerf(int style, bool graph);
  // Opens the inventory window (UIItemWnd), empty: its frame, side tabs and buttons.
  void OpenInventory();
  // The code page of the game's texts (g_textCodePage), for the preview's own input and output of them.
  unsigned TextCodePage();
  // One step of the game's input: the cursor in screen pixels and what each button did since the last step
  // (the game's MouseButtonState values).
  void StepMouse(int x, int y, int left, int right, int wheel);
  // What the game does with its windows every frame besides input and drawing (UIWindowMgr::UpdateFrameWindows).
  void ProcessWindows();
  // Draws the game's windows into `pixels` (width * height, 0x00RRGGBB, top row first).
  void DrawScreen(unsigned* pixels, int width, int height);
  // What the game answered when the plugin asked the player to confirm: recorded, and given back on a replay.
  extern std::vector<int> g_replayAnswers;
  extern std::vector<int> g_givenAnswers;
}

#endif
