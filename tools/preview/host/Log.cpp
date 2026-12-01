// The preview's log, its own symbols (names for what the plugin resolves by name and for what is missing), and
// PreviewMissing, which every generated stand-in of a game function calls.
#include "Preview.h"

#include <windows.h>

#include <dbghelp.h>

#include <cstdarg>
#include <cstdio>
#include <map>

namespace preview {
  namespace {
    std::string g_lastLine;
    // The last thing that went wrong, shown until the next line the user runs.
    std::string g_problem;
    bool g_symbols;
    bool g_started;

    // Public symbols by their decorated name: what a plugin passes to RoHostApi::Resolve.
    bool Symbols() {
      static bool tried;
      if (!tried) {
        tried = true;
        const HANDLE process = GetCurrentProcess();
        SymSetOptions((SymGetOptions() | SYMOPT_PUBLICS_ONLY | SYMOPT_FAIL_CRITICAL_ERRORS) & ~(SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS));
        char path[MAX_PATH];
        GetModuleFileNameA(nullptr, path, sizeof(path));
        std::string directory = path;
        directory.erase(directory.find_last_of("\\/"));
        g_symbols = SymInitialize(process, directory.c_str(), FALSE) &&
                    SymLoadModuleEx(process, nullptr, path, nullptr, reinterpret_cast<DWORD64>(GetModuleHandleA(nullptr)), 0, nullptr, 0) != 0;
      }
      return g_symbols;
    }
  }

  void LogV(const char* format, va_list arguments) {
    char line[2048];
    std::vsnprintf(line, sizeof(line), format, arguments);
    g_lastLine = line;
    static FILE* file = std::fopen((g_options.stateDir + "\\preview.log").c_str(), "w");
    if (file != nullptr) {
      std::fprintf(file, "%s\n", line);
      std::fflush(file);
    }
  }

  void Log(const char* format, ...) {
    va_list arguments;
    va_start(arguments, format);
    LogV(format, arguments);
    va_end(arguments);
  }

  namespace {
    std::string NameAt(DWORD64 address) {
      char storage[sizeof(SYMBOL_INFO) + 1024] = {};
      SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
      symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      symbol->MaxNameLen = 1024;
      DWORD64 offset = 0;
      char text[64];
      if (!Symbols() || !SymFromAddr(GetCurrentProcess(), address, &offset, symbol)) {
        std::snprintf(text, sizeof(text), "%08X", static_cast<unsigned>(address));
        return text;
      }
      std::snprintf(text, sizeof(text), "+%X", static_cast<unsigned>(offset));
      return Undecorate(symbol->Name) + text;
    }

    // A crash in the game's or the plugin's code: where, and how it got there, in the log before the process ends.
    LONG WINAPI Crashed(EXCEPTION_POINTERS* information) {
      const EXCEPTION_RECORD* record = information->ExceptionRecord;
      std::string text = NameAt(reinterpret_cast<DWORD64>(record->ExceptionAddress));
      CONTEXT context = *information->ContextRecord;
      STACKFRAME64 frame = {};
      frame.AddrPC.Offset = context.Eip;
      frame.AddrPC.Mode = AddrModeFlat;
      frame.AddrFrame.Offset = context.Ebp;
      frame.AddrFrame.Mode = AddrModeFlat;
      frame.AddrStack.Offset = context.Esp;
      frame.AddrStack.Mode = AddrModeFlat;
      for (int depth = 0; depth < 14 && StackWalk64(IMAGE_FILE_MACHINE_I386, GetCurrentProcess(), GetCurrentThread(), &frame, &context, nullptr,
                                                    SymFunctionTableAccess64, SymGetModuleBase64, nullptr);
           ++depth) {
        if (depth > 0 && frame.AddrPC.Offset != 0) {
          text += " <- " + NameAt(frame.AddrPC.Offset);
        }
      }
      Log("preview: crashed with exception %08X%s%08X in %s", static_cast<unsigned>(record->ExceptionCode),
          record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2 ? (record->ExceptionInformation[0] ? " writing " : " reading ")
                                                                                               : " ",
          record->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && record->NumberParameters >= 2 ? static_cast<unsigned>(record->ExceptionInformation[1]) : 0u,
          text.c_str());
      return EXCEPTION_EXECUTE_HANDLER;
    }
  }

  namespace {
    // An exception nothing could catch (thrown through a noexcept function or a destructor of the game's): the
    // missing game function it names, if that is what it was, and the way there.
    void Terminated() {
      try {
        if (std::current_exception()) {
          std::rethrow_exception(std::current_exception());
        }
        Log("preview: std::terminate called by %s", Callers(1).c_str());
      } catch (const MissingGameCode& missing) {
        Report(missing, "in code that cannot be interrupted (the preview ends)");
      } catch (const std::exception& error) {
        Log("preview: ended by an exception nothing caught: %s (%s)", error.what(), Callers(1).c_str());
      } catch (...) {
        Log("preview: ended by an exception nothing caught (%s)", Callers(1).c_str());
      }
      ExitProcess(5);
    }

    void InvalidParameter(const wchar_t*, const wchar_t*, const wchar_t*, unsigned, std::uintptr_t) {
      Log("preview: the C runtime was given an invalid parameter by %s", Callers(1).c_str());
      ExitProcess(5);
    }

    void PureCall() {
      Log("preview: a pure virtual function was called by %s", Callers(1).c_str());
      ExitProcess(5);
    }
  }

  void Started() {
    g_started = true;
    SetUnhandledExceptionFilter(&Crashed);
    std::set_terminate(&Terminated);
    _set_invalid_parameter_handler(&InvalidParameter);
    _set_purecall_handler(&PureCall);
  }

  bool HasStarted() {
    return g_started;
  }

  const std::string& LastLine() {
    return g_problem.empty() ? g_lastLine : g_problem;
  }

  bool LastLineIsError() {
    return !g_problem.empty();
  }

  void ClearProblem() {
    g_problem.clear();
  }

  std::string Undecorate(const char* decorated) {
    char text[1024];
    if (UnDecorateSymbolName(decorated, text, sizeof(text), UNDNAME_NAME_ONLY) == 0) {
      return decorated;
    }
    return text;
  }

  void* SymbolAddress(const char* decorated) {
    // resolve.txt (preview.py): a name the game's objects in the preview do not define is the symbol of its stand-in.
    static std::map<std::string, std::string> actual;
    static bool read;
    if (!read) {
      read = true;
      if (FILE* file = std::fopen((g_options.stateDir + "\\resolve.txt").c_str(), "rb")) {
        char line[4096];
        while (std::fgets(line, sizeof(line), file) != nullptr) {
          std::string text = line;
          text.erase(text.find_last_not_of("\r\n") + 1);
          const std::size_t tab = text.find('\t');
          if (tab != std::string::npos) {
            actual[text.substr(0, tab)] = text.substr(tab + 1);
          }
        }
        std::fclose(file);
      }
    }
    if (const auto entry = actual.find(decorated); entry != actual.end()) {
      decorated = entry->second.c_str();
    }
    char storage[sizeof(SYMBOL_INFO) + 1024] = {};
    SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
    symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
    symbol->MaxNameLen = 1024;
    if (!Symbols() || !SymFromName(GetCurrentProcess(), decorated, symbol)) {
      return nullptr;
    }
    return reinterpret_cast<void*>(static_cast<std::uintptr_t>(symbol->Address));
  }

  // The functions that led here, nearest first, by name.
  std::string Callers(int skip) {
    void* frames[10];
    const USHORT count = CaptureStackBackTrace(skip + 1, 10, frames, nullptr);
    std::string text;
    for (USHORT index = 0; index < count && Symbols(); ++index) {
      char storage[sizeof(SYMBOL_INFO) + 1024] = {};
      SYMBOL_INFO* symbol = reinterpret_cast<SYMBOL_INFO*>(storage);
      symbol->SizeOfStruct = sizeof(SYMBOL_INFO);
      symbol->MaxNameLen = 1024;
      DWORD64 offset = 0;
      if (!SymFromAddr(GetCurrentProcess(), reinterpret_cast<DWORD64>(frames[index]), &offset, symbol)) {
        continue;
      }
      const std::string name = Undecorate(symbol->Name);
      if (name == "WinMain" || name.find("stub_") == 0) {
        continue;
      }
      text += text.empty() ? name : " <- " + name;
    }
    return text;
  }

  void Report(const MissingGameCode& missing, const char* during) {
    Log("%s: needs game code the preview does not have: %s [%s], called by %s. Add the object that defines it to "
        "tools/preview/game-objects.txt, or a stand-in to tools/preview/host/Game.cpp",
        during, Undecorate(missing.name.c_str()).c_str(), missing.name.c_str(), missing.callers.empty() ? "?" : missing.callers.c_str());
    g_problem = g_lastLine;
  }
}

// Called by the stand-in of a destructor nothing in the preview defines (stubs.cpp): what the object owned stays
// allocated, and the preview goes on.
extern "C" void __cdecl PreviewSkipped(const char* decorated) {
  static std::map<std::string, bool> reported;
  if (preview::HasStarted() && !reported[decorated]) {
    reported[decorated] = true;
    preview::Log("preview: skipped %s, game code the preview does not have (add the object that defines it to tools/preview/game-objects.txt)",
                 preview::Undecorate(decorated).c_str());
  }
}

// Called by the stand-in of a game function nothing in the preview defines (stubs.cpp).
extern "C" void __cdecl PreviewMissing(const char* decorated) {
  if (!preview::HasStarted()) {
    // WinMain has not read the command line yet: the log's folder is taken from it here.
    const std::string command = GetCommandLineA();
    const std::size_t state = command.find("--state ");
    if (state != std::string::npos && preview::g_options.stateDir.empty()) {
      const bool quoted = command[state + 8] == '"';
      const std::size_t begin = state + 8 + (quoted ? 1 : 0);
      preview::g_options.stateDir = command.substr(begin, command.find(quoted ? '"' : ' ', begin) - begin);
    }
    preview::Report(preview::MissingGameCode{decorated, preview::Callers(1)}, "a static constructor of the game's objects in the preview");
    if (command.find("--shot") == std::string::npos) {
      MessageBoxA(nullptr, preview::LastLine().c_str(), "Plugin preview", MB_OK | MB_ICONERROR);
    }
    TerminateProcess(GetCurrentProcess(), 4);
  }
  throw preview::MissingGameCode{decorated, preview::Callers(1)};
}
