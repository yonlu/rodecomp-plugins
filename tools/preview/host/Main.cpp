// Preview.exe: a window with the game's screen in it, the mouse fed to the game as the game reads it, a line to type
// chat commands into, and the watcher's build state (tools/preview/preview.py starts it and replaces it after every
// build).
//
// What was done in the preview is written down as it happens (session.txt: chat lines, clicks, answers, where the
// cursor rests) and done again by the build that replaces it, so the window is back in the state it was looked at:
// the same trees, the same planned ranks, the same description open.
#include "Preview.h"

#include <windows.h>

#include <windowsx.h>

#include <cstdio>
#include <cstdlib>

namespace preview {
  Options g_options;
}

namespace {
  using namespace preview;

  constexpr wchar_t kClass[] = L"RodecompPluginPreview";
  constexpr int kStrip = 46;
  constexpr unsigned kBackdrop = 0x00405060;
  constexpr UINT kTick = 1;
  // The game's MouseButtonState.
  enum { kIdle = 0, kPressed = 1, kHeld = 2, kReleased = 3, kDoubleClicked = 4 };

  struct MouseEvent {
    int x;
    int y;
    int left;
    int right;
    int wheel;
  };

  HWND g_window;
  HWND g_edit;
  WNDPROC g_editProc;
  HFONT g_font;
  HFONT g_mono;
  std::vector<unsigned> g_screen;
  std::vector<MouseEvent> g_events;
  int g_zoom = 1;
  int g_mouseX = -1;
  int g_mouseY = -1;
  bool g_leftDown;
  bool g_rightDown;
  bool g_topmost;
  FILE* g_session;
  std::string g_buildState;
  std::string g_buildText;
  FILETIME g_statusTime;
  DWORD g_restWritten;

  std::string StatePath(const char* name) {
    return g_options.stateDir + "\\" + name;
  }

  void Record(const char* format, ...) {
    if (g_session == nullptr) {
      return;
    }
    va_list arguments;
    va_start(arguments, format);
    std::vfprintf(g_session, format, arguments);
    va_end(arguments);
    std::fputc('\n', g_session);
    std::fflush(g_session);
  }

  void Step(const MouseEvent& event, bool record) {
    const std::size_t answers = g_givenAnswers.size();
    StepMouse(event.x, event.y, event.left, event.right, event.wheel);
    if (record && (event.left == kPressed || event.left == kReleased || event.left == kDoubleClicked || event.right == kPressed ||
                   event.right == kReleased || event.right == kDoubleClicked || event.wheel != 0)) {
      Record("M %d %d %d %d %d", event.x, event.y, event.left, event.right, event.wheel);
    }
    for (std::size_t index = answers; record && index < g_givenAnswers.size(); ++index) {
      Record("A %d", g_givenAnswers[index]);
    }
  }

  // Twice: the game tells a resting cursor (OnMouseHover, which shows tooltips) from a moving one by its last place.
  void Rest(int x, int y) {
    Step({x, y, kIdle, kIdle, 0}, false);
    Step({x, y, kIdle, kIdle, 0}, false);
  }

  // A line typed into the preview: a chat line for the game, or with ! something the preview does itself.
  void RunLine(const std::string& line, bool record) {
    if (line.empty()) {
      return;
    }
    if (record) {
      Record("C %s", line.c_str());
      ClearProblem();
    }
    int x = 0;
    int y = 0;
    if (line[0] != '!') {
      const std::size_t answers = g_givenAnswers.size();
      RunChatLine(line.c_str());
      for (std::size_t index = answers; record && index < g_givenAnswers.size(); ++index) {
        Record("A %d", g_givenAnswers[index]);
      }
    } else if (std::sscanf(line.c_str(), "!job %d", &x) == 1) {
      SetJob(x);
    } else if (line == "!talents") {
      SampleTalents();
    } else if (std::sscanf(line.c_str(), "!boss %d", &x) == 1) {
      SampleBoss(x);
    } else if (std::sscanf(line.c_str(), "!perf %d %d", &x, &y) >= 1) {
      SamplePerf(x, y != 0);
    } else if (line == "!inventory") {
      OpenInventory();
    } else if (std::sscanf(line.c_str(), "!move %d %d", &x, &y) == 2) {
      g_mouseX = x;
      g_mouseY = y;
      Rest(x, y);
    } else if (std::sscanf(line.c_str(), "!click %d %d", &x, &y) == 2) {
      Step({x, y, kIdle, kIdle, 0}, false);
      Step({x, y, kPressed, kIdle, 0}, false);
      Step({x, y, kReleased, kIdle, 0}, false);
    } else if (std::sscanf(line.c_str(), "!rclick %d %d", &x, &y) == 2) {
      Step({x, y, kIdle, kIdle, 0}, false);
      Step({x, y, kIdle, kPressed, 0}, false);
      Step({x, y, kIdle, kReleased, 0}, false);
    } else if (int toX = 0, toY = 0; std::sscanf(line.c_str(), "!drag %d %d %d %d", &x, &y, &toX, &toY) == 4) {
      Step({x, y, kIdle, kIdle, 0}, false);
      Step({x, y, kPressed, kIdle, 0}, false);
      Step({(x + toX) / 2, (y + toY) / 2, kHeld, kIdle, 0}, false);
      Step({toX, toY, kHeld, kIdle, 0}, false);
      Step({toX, toY, kReleased, kIdle, 0}, false);
    } else if (std::sscanf(line.c_str(), "!wait %d", &x) == 1) {
      // Frames go by while it waits, as in the game.
      for (const DWORD until = GetTickCount() + static_cast<DWORD>(x); static_cast<int>(until - GetTickCount()) > 0;) {
        ProcessWindows();
        Sleep(16);
      }
    } else {
      Log("preview: unknown line \"%s\" (!job N, !talents, !boss N, !perf STYLE GRAPH, !inventory, !move X Y, !click X Y, !rclick X Y, !drag X Y X Y, !wait MS, or a chat line)", line.c_str());
    }
  }

  // Does again what the build before this one was told, then leaves the cursor where it rested.
  void Replay() {
    std::vector<std::string> lines;
    if (FILE* file = std::fopen(StatePath("session.txt").c_str(), "rb")) {
      char line[2048];
      while (std::fgets(line, sizeof(line), file) != nullptr) {
        std::string text = line;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
          text.pop_back();
        }
        lines.push_back(text);
      }
      std::fclose(file);
    }
    for (const std::string& line : lines) {
      if (line.compare(0, 2, "A ") == 0) {
        g_replayAnswers.push_back(std::atoi(line.c_str() + 2));
      }
    }
    for (const std::string& line : lines) {
      MouseEvent event = {};
      if (line.compare(0, 2, "C ") == 0) {
        RunLine(line.substr(2), false);
      } else if (std::sscanf(line.c_str(), "M %d %d %d %d %d", &event.x, &event.y, &event.left, &event.right, &event.wheel) == 5) {
        Step({event.x, event.y, kIdle, kIdle, 0}, false);
        Step(event, false);
      } else if (std::sscanf(line.c_str(), "P %d %d", &event.x, &event.y) == 2) {
        g_mouseX = event.x;
        g_mouseY = event.y;
      }
    }
    g_replayAnswers.clear();
    if (g_mouseX >= 0) {
      Rest(g_mouseX, g_mouseY);
    }
  }

  // The picture of --backdrop, as the screen's pixels; empty without one, or when it is not a plain .bmp of the
  // screen's size.
  std::vector<unsigned> g_backdrop;

  void LoadBackdrop() {
    FILE* in = g_options.backdrop.empty() ? nullptr : std::fopen(g_options.backdrop.c_str(), "rb");
    if (in == nullptr) {
      return;
    }
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    const bool read = std::fread(&file, sizeof(file), 1, in) == 1 && std::fread(&info, sizeof(info), 1, in) == 1;
    const int bytes = info.biBitCount / 8;
    const bool flipped = info.biHeight > 0;
    const int height = flipped ? info.biHeight : -info.biHeight;
    if (read && file.bfType == 0x4D42 && info.biCompression == BI_RGB && (bytes == 3 || bytes == 4) && info.biWidth == g_options.width &&
        height == g_options.height) {
      const std::size_t stride = (static_cast<std::size_t>(info.biWidth) * bytes + 3) & ~std::size_t{3};
      std::vector<unsigned char> row(stride);
      g_backdrop.assign(g_screen.size(), kBackdrop);
      std::fseek(in, static_cast<long>(file.bfOffBits), SEEK_SET);
      for (int line = 0; line < height && std::fread(row.data(), 1, stride, in) == stride; ++line) {
        unsigned* out = g_backdrop.data() + static_cast<std::size_t>(flipped ? height - 1 - line : line) * info.biWidth;
        for (int x = 0; x < info.biWidth; ++x) {
          out[x] = row[x * bytes] | (row[x * bytes + 1] << 8) | (row[x * bytes + 2] << 16);
        }
      }
    }
    std::fclose(in);
  }

  void Draw() {
    if (g_backdrop.size() == g_screen.size()) {
      g_screen = g_backdrop;
    } else {
      std::fill(g_screen.begin(), g_screen.end(), kBackdrop);
    }
    DrawScreen(g_screen.data(), g_options.width, g_options.height);
  }

  bool WriteBitmap(const std::string& path) {
    BITMAPFILEHEADER file = {};
    BITMAPINFOHEADER info = {};
    info.biSize = sizeof(info);
    info.biWidth = g_options.width;
    info.biHeight = -g_options.height;
    info.biPlanes = 1;
    info.biBitCount = 32;
    file.bfType = 0x4D42;
    file.bfOffBits = sizeof(file) + sizeof(info);
    file.bfSize = file.bfOffBits + static_cast<DWORD>(g_screen.size() * 4);
    FILE* out = std::fopen(path.c_str(), "wb");
    if (out == nullptr) {
      return false;
    }
    std::fwrite(&file, sizeof(file), 1, out);
    std::fwrite(&info, sizeof(info), 1, out);
    std::fwrite(g_screen.data(), 4, g_screen.size(), out);
    std::fclose(out);
    return true;
  }

  void CopyToClipboard() {
    const std::size_t bytes = g_screen.size() * 4;
    HGLOBAL memory = GlobalAlloc(GMEM_MOVEABLE, sizeof(BITMAPINFOHEADER) + bytes);
    if (memory == nullptr || !OpenClipboard(g_window)) {
      return;
    }
    BITMAPINFOHEADER* info = static_cast<BITMAPINFOHEADER*>(GlobalLock(memory));
    *info = {};
    info->biSize = sizeof(*info);
    info->biWidth = g_options.width;
    info->biHeight = g_options.height;
    info->biPlanes = 1;
    info->biBitCount = 32;
    unsigned* pixels = reinterpret_cast<unsigned*>(info + 1);
    for (int row = 0; row < g_options.height; ++row) {
      std::memcpy(pixels + row * g_options.width, g_screen.data() + (g_options.height - 1 - row) * g_options.width, g_options.width * 4);
    }
    GlobalUnlock(memory);
    EmptyClipboard();
    SetClipboardData(CF_DIB, memory);
    CloseClipboard();
    Log("preview: the screen is on the clipboard");
  }

  void SaveWindowState() {
    RECT bounds;
    if (g_window != nullptr && !IsIconic(g_window) && GetWindowRect(g_window, &bounds)) {
      if (FILE* file = std::fopen(StatePath("window.txt").c_str(), "w")) {
        std::fprintf(file, "%ld %ld %d %d\n", bounds.left, bounds.top, g_zoom, g_topmost ? 1 : 0);
        std::fclose(file);
      }
    }
  }

  void FitWindow() {
    RECT bounds = {0, 0, g_options.width * g_zoom, g_options.height * g_zoom + kStrip};
    const DWORD style = static_cast<DWORD>(GetWindowLongW(g_window, GWL_STYLE));
    AdjustWindowRect(&bounds, style, FALSE);
    SetWindowPos(g_window, g_topmost ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, bounds.right - bounds.left, bounds.bottom - bounds.top,
                 SWP_NOMOVE | SWP_NOACTIVATE);
    MoveWindow(g_edit, 4, g_options.height * g_zoom + 22, g_options.width * g_zoom - 8, 21, TRUE);
    InvalidateRect(g_window, nullptr, TRUE);
    SaveWindowState();
  }

  void ReadBuildStatus() {
    WIN32_FILE_ATTRIBUTE_DATA data;
    if (!GetFileAttributesExA(StatePath("status.txt").c_str(), GetFileExInfoStandard, &data) ||
        CompareFileTime(&data.ftLastWriteTime, &g_statusTime) == 0) {
      return;
    }
    g_statusTime = data.ftLastWriteTime;
    std::string text;
    if (FILE* file = std::fopen(StatePath("status.txt").c_str(), "rb")) {
      char buffer[4096];
      for (std::size_t read; (read = std::fread(buffer, 1, sizeof(buffer), file)) > 0;) {
        text.append(buffer, read);
      }
      std::fclose(file);
    }
    text.erase(std::remove(text.begin(), text.end(), '\r'), text.end());
    const std::size_t end = text.find('\n');
    g_buildState = text.substr(0, end);
    g_buildText = end == std::string::npos ? std::string() : text.substr(end + 1);
    InvalidateRect(g_window, nullptr, FALSE);
  }

  void Tick() {
    POINT cursor;
    GetCursorPos(&cursor);
    ScreenToClient(g_window, &cursor);
    const bool inside = cursor.x >= 0 && cursor.y >= 0 && cursor.x < g_options.width * g_zoom && cursor.y < g_options.height * g_zoom;
    if (inside || g_leftDown || g_rightDown) {
      g_mouseX = cursor.x / g_zoom;
      g_mouseY = cursor.y / g_zoom;
    }
    if (g_events.empty()) {
      Step({g_mouseX, g_mouseY, g_leftDown ? kHeld : kIdle, g_rightDown ? kHeld : kIdle, 0}, false);
    } else {
      std::vector<MouseEvent> events;
      events.swap(g_events);
      for (const MouseEvent& event : events) {
        Step(event, true);
      }
    }
    // Where the cursor rests, for the build that replaces this one.
    static int restX = -2;
    static int restY = -2;
    if ((restX != g_mouseX || restY != g_mouseY) && GetTickCount() - g_restWritten > 300) {
      restX = g_mouseX;
      restY = g_mouseY;
      g_restWritten = GetTickCount();
      Record("P %d %d", restX, restY);
    }
    ReadBuildStatus();
    ProcessWindows();
    Draw();
    RECT screen = {0, 0, g_options.width * g_zoom, g_options.height * g_zoom + 21};
    InvalidateRect(g_window, &screen, FALSE);
  }

  void Paint(HDC dc) {
    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof(info.bmiHeader);
    info.bmiHeader.biWidth = g_options.width;
    info.bmiHeader.biHeight = -g_options.height;
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    SetStretchBltMode(dc, COLORONCOLOR);
    StretchDIBits(dc, 0, 0, g_options.width * g_zoom, g_options.height * g_zoom, 0, 0, g_options.width, g_options.height, g_screen.data(), &info,
                  DIB_RGB_COLORS, SRCCOPY);

    const int width = g_options.width * g_zoom;
    const int top = g_options.height * g_zoom;
    const bool failed = g_buildState == "failed";
    const bool building = g_buildState == "building";
    if (failed && !g_buildText.empty()) {
      // As tall as the compiler's words, and no more than half the screen: the last good build stays in view.
      const UINT format = DT_LEFT | DT_TOP | DT_WORDBREAK | DT_NOPREFIX | DT_EXPANDTABS;
      SelectObject(dc, g_mono);
      RECT text = {22, 20, width - 22, top};
      DrawTextA(dc, g_buildText.c_str(), -1, &text, format | DT_CALCRECT);
      text.right = width - 22;
      text.bottom = std::min<LONG>(text.bottom, top / 2);
      RECT panel = {12, 12, width - 12, text.bottom + 8};
      HBRUSH brush = CreateSolidBrush(RGB(48, 16, 16));
      FillRect(dc, &panel, brush);
      DeleteObject(brush);
      SetBkMode(dc, TRANSPARENT);
      SetTextColor(dc, RGB(255, 214, 204));
      DrawTextA(dc, g_buildText.c_str(), -1, &text, format);
    }

    RECT strip = {0, top, width, top + 21};
    HBRUSH brush = CreateSolidBrush(failed ? RGB(120, 30, 30) : building ? RGB(128, 100, 20) : LastLineIsError() ? RGB(96, 40, 40) : RGB(40, 40, 44));
    FillRect(dc, &strip, brush);
    DeleteObject(brush);
    std::string text = failed     ? "Build failed: still showing the last good build. " + g_buildText.substr(0, g_buildText.find('\n'))
                       : building ? std::string("Building...")
                                  : LastLine();
    const int count = MultiByteToWideChar(TextCodePage(), 0, text.c_str(), -1, nullptr, 0);
    std::wstring wide(count > 0 ? count : 1, L'\0');
    MultiByteToWideChar(TextCodePage(), 0, text.c_str(), -1, wide.data(), count);
    strip.left += 6;
    SelectObject(dc, g_font);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, RGB(236, 236, 236));
    DrawTextW(dc, wide.c_str(), -1, &strip, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX);
  }

  void Queue(LPARAM position, int left, int right, int wheel) {
    g_mouseX = GET_X_LPARAM(position) / g_zoom;
    g_mouseY = GET_Y_LPARAM(position) / g_zoom;
    g_events.push_back({g_mouseX, g_mouseY, left, right, wheel});
  }

  // Ends the process without the destructors of the game's globals, which reach for parts of the game that never
  // started here.
  [[noreturn]] void Leave(int code) {
    if (g_session != nullptr) {
      std::fclose(g_session);
    }
    std::fflush(nullptr);
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(code));
    std::abort();
  }

  // A fresh preview of the same build, nothing done yet but the lines it was started with: the watcher starts one
  // when this one ends with this code.
  constexpr int kStartAfresh = 10;
  void Restart() {
    SaveWindowState();
    Leave(kStartAfresh);
  }

  LRESULT CALLBACK EditProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_KEYDOWN && wParam == VK_RETURN) {
      wchar_t wide[512];
      GetWindowTextW(window, wide, 512);
      char text[1024];
      WideCharToMultiByte(TextCodePage(), 0, wide, -1, text, sizeof(text), nullptr, nullptr);
      RunLine(text, true);
      SendMessageW(window, EM_SETSEL, 0, -1);
      return 0;
    }
    if (message == WM_KEYDOWN && wParam == VK_ESCAPE) {
      SetFocus(g_window);
      return 0;
    }
    if (message == WM_CHAR && (wParam == VK_RETURN || wParam == VK_ESCAPE)) {
      return 0;
    }
    return CallWindowProcW(g_editProc, window, message, wParam, lParam);
  }

  LRESULT CALLBACK WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
    case WM_TIMER:
      Tick();
      return 0;
    case WM_PAINT: {
      PAINTSTRUCT paint;
      Paint(BeginPaint(window, &paint));
      EndPaint(window, &paint);
      return 0;
    }
    case WM_ERASEBKGND: {
      RECT client;
      GetClientRect(window, &client);
      client.top = g_options.height * g_zoom + 21;
      FillRect(reinterpret_cast<HDC>(wParam), &client, static_cast<HBRUSH>(GetStockObject(DKGRAY_BRUSH)));
      return 1;
    }
    case WM_LBUTTONDOWN:
      SetFocus(window);
      SetCapture(window);
      g_leftDown = true;
      Queue(lParam, kPressed, g_rightDown ? kHeld : kIdle, 0);
      return 0;
    case WM_LBUTTONDBLCLK:
      SetCapture(window);
      g_leftDown = true;
      Queue(lParam, kDoubleClicked, g_rightDown ? kHeld : kIdle, 0);
      return 0;
    case WM_LBUTTONUP:
      g_leftDown = false;
      Queue(lParam, kReleased, g_rightDown ? kHeld : kIdle, 0);
      if (!g_rightDown) {
        ReleaseCapture();
      }
      return 0;
    case WM_RBUTTONDOWN:
    case WM_RBUTTONDBLCLK:
      SetFocus(window);
      SetCapture(window);
      g_rightDown = true;
      Queue(lParam, g_leftDown ? kHeld : kIdle, message == WM_RBUTTONDOWN ? kPressed : kDoubleClicked, 0);
      return 0;
    case WM_RBUTTONUP:
      g_rightDown = false;
      Queue(lParam, g_leftDown ? kHeld : kIdle, kReleased, 0);
      if (!g_leftDown) {
        ReleaseCapture();
      }
      return 0;
    case WM_MOUSEWHEEL:
      g_events.push_back({g_mouseX, g_mouseY, g_leftDown ? kHeld : kIdle, g_rightDown ? kHeld : kIdle, GET_WHEEL_DELTA_WPARAM(wParam) > 0 ? 1 : -1});
      return 0;
    case WM_KEYDOWN:
      if (wParam >= '1' && wParam <= '4' && GetKeyState(VK_CONTROL) < 0) {
        g_zoom = static_cast<int>(wParam - '0');
        FitWindow();
      } else if (wParam == 'C' && GetKeyState(VK_CONTROL) < 0) {
        CopyToClipboard();
      } else if (wParam == 'T' && GetKeyState(VK_CONTROL) < 0) {
        g_topmost = !g_topmost;
        FitWindow();
        Log("preview: %s", g_topmost ? "stays on top of other windows" : "no longer stays on top");
      } else if (wParam == VK_F5) {
        Restart();
      } else if (wParam == VK_RETURN || wParam == VK_OEM_2 || wParam == VK_DIVIDE) {
        SetFocus(g_edit);
        if (wParam != VK_RETURN) {
          SetWindowTextW(g_edit, L"/");
          SendMessageW(g_edit, EM_SETSEL, 1, 1);
        }
      }
      return 0;
    case WM_EXITSIZEMOVE:
      SaveWindowState();
      return 0;
    case WM_DESTROY:
      SaveWindowState();
      PostQuitMessage(0);
      return 0;
    }
    return DefWindowProcW(window, message, wParam, lParam);
  }

  std::string Narrow(const wchar_t* wide) {
    char text[2048];
    WideCharToMultiByte(1252, 0, wide, -1, text, sizeof(text), nullptr, nullptr);
    return text;
  }

  void ParseOptions() {
    int count = 0;
    wchar_t** arguments = CommandLineToArgvW(GetCommandLineW(), &count);
    for (int index = 1; index < count; ++index) {
      const std::wstring name = arguments[index];
      const bool more = index + 1 < count;
      if (name == L"--replace") {
        g_options.replace = true;
      } else if (!more) {
        continue;
      } else if (name == L"--plugin") {
        g_options.plugin = Narrow(arguments[++index]);
      } else if (name == L"--plugin-dir") {
        g_options.pluginDir = Narrow(arguments[++index]);
      } else if (name == L"--state") {
        g_options.stateDir = Narrow(arguments[++index]);
      } else if (name == L"--shot") {
        g_options.shot = Narrow(arguments[++index]);
      } else if (name == L"--backdrop") {
        g_options.backdrop = Narrow(arguments[++index]);
      } else if (name == L"--run") {
        g_options.run.push_back(Narrow(arguments[++index]));
      } else if (name == L"--job") {
        g_options.job = _wtoi(arguments[++index]);
      } else if (name == L"--screen") {
        swscanf_s(arguments[++index], L"%dx%d", &g_options.width, &g_options.height);
      }
    }
    LocalFree(arguments);
  }

  BOOL CALLBACK CloseOlder(HWND window, LPARAM) {
    wchar_t name[64];
    if (window != g_window && GetClassNameW(window, name, 64) > 0 && std::wcscmp(name, kClass) == 0) {
      PostMessageW(window, WM_CLOSE, 0, 0);
    }
    return TRUE;
  }
}

int WINAPI WinMain(HINSTANCE instance, HINSTANCE, LPSTR, int) {
  ParseOptions();
  if (g_options.stateDir.empty() || g_options.pluginDir.empty()) {
    MessageBoxW(nullptr, L"Start the preview with tools/preview/preview.py.", L"Plugin preview", MB_OK);
    return 2;
  }
  g_screen.assign(static_cast<std::size_t>(g_options.width) * g_options.height, kBackdrop);
  LoadBackdrop();
  bool started = false;
  try {
    started = StartGame();
  } catch (const MissingGameCode& missing) {
    Report(missing, "starting the game's part");
  }

  if (!g_options.shot.empty()) {
    for (const std::string& line : g_options.run) {
      RunLine(line, false);
    }
    if (g_mouseX >= 0) {
      Rest(g_mouseX, g_mouseY);
    }
    Draw();
    const bool problem = !started || LastLineIsError();
    Leave(WriteBitmap(g_options.shot) && !problem ? 0 : 3);
  }

  if (g_options.replace) {
    Replay();
    g_session = std::fopen(StatePath("session.txt").c_str(), "ab");
  } else {
    g_session = std::fopen(StatePath("session.txt").c_str(), "wb");
    for (const std::string& line : g_options.run) {
      RunLine(line, true);
    }
  }

  long left = CW_USEDEFAULT;
  long top = CW_USEDEFAULT;
  if (FILE* file = std::fopen(StatePath("window.txt").c_str(), "r")) {
    int topmost = 0;
    if (std::fscanf(file, "%ld %ld %d %d", &left, &top, &g_zoom, &topmost) != 4 || g_zoom < 1 || g_zoom > 4) {
      left = top = CW_USEDEFAULT;
      g_zoom = 1;
    }
    g_topmost = topmost != 0;
    std::fclose(file);
  }

  WNDCLASSW windowClass = {};
  windowClass.style = CS_DBLCLKS;
  windowClass.lpfnWndProc = WindowProc;
  windowClass.hInstance = instance;
  windowClass.hCursor = LoadCursorW(nullptr, MAKEINTRESOURCEW(32512));
  windowClass.lpszClassName = kClass;
  RegisterClassW(&windowClass);
  const std::wstring title = std::wstring(g_options.plugin.begin(), g_options.plugin.end()) + L" preview";
  const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  g_window = CreateWindowExW(0, kClass, title.c_str(), style, left, top, 400, 300, nullptr, nullptr, instance, nullptr);
  g_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"", WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL, 0, 0, 10, 10, g_window, nullptr, instance, nullptr);
  NONCLIENTMETRICSW metrics = {sizeof(metrics)};
  SystemParametersInfoW(SPI_GETNONCLIENTMETRICS, sizeof(metrics), &metrics, 0);
  g_font = CreateFontIndirectW(&metrics.lfMessageFont);
  g_mono = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, FIXED_PITCH, L"Consolas");
  SendMessageW(g_edit, WM_SETFONT, reinterpret_cast<WPARAM>(g_font), TRUE);
  g_editProc = reinterpret_cast<WNDPROC>(SetWindowLongPtrW(g_edit, GWLP_WNDPROC, reinterpret_cast<LONG_PTR>(EditProc)));
  FitWindow();
  Draw();
  if (!LastLineIsError()) {
    Log("Click in the screen as in the game. Enter or / types a chat line (e.g. /talent priest). Ctrl+1..4 zoom, Ctrl+C copy, "
        "Ctrl+T on top, F5 start over.");
  }
  // The build before this one had the keyboard or not: a replacement must not take it from the editor.
  ShowWindow(g_window, g_options.replace ? SW_SHOWNOACTIVATE : SW_SHOWNORMAL);
  EnumWindows(CloseOlder, 0);
  SetTimer(g_window, kTick, 16, nullptr);

  MSG message;
  while (GetMessageW(&message, nullptr, 0, 0) > 0) {
    TranslateMessage(&message);
    DispatchMessageW(&message);
  }
  Leave(0);
}
