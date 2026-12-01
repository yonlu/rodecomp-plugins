// RoPluginHost's API for the plugins compiled into the preview: the same hook chains (Plugins/Host/Host.cpp's Chain),
// settings read from build/preview/settings.txt (the plugins' defaults and the --set values), and the log.
#include "Preview.h"

#include "RoPlugin.h"

#include <windows.h>

#include <MinHook.h>

#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <map>

struct PreviewPlugin {
  const char* name;
  bool (*init)(const RoHostApi*);
};
// plugins.cpp, generated: the plugin and the plugins it depends on, dependencies first.
extern "C" const PreviewPlugin g_previewPlugins[];

namespace preview {
  namespace {
    // "<plugin>\t<key>" -> the setting's value, or a list's elements.
    std::map<std::string, std::vector<std::string>> g_settings;
    std::map<std::string, bool> g_loaded;

    struct HookChain {
      std::uint8_t* relay;
      const void* head;
      void* trampoline;
      std::string order;
    };
    std::map<void*, HookChain> g_hooks;
    std::map<void*, std::string> g_replaced;
    std::uint8_t* g_relays;
    std::size_t g_relaysUsed;

    std::uint8_t* NewRelay(const void* const* head) {
      constexpr std::size_t size = 6;
      if (g_relays == nullptr || g_relaysUsed + size > 4096) {
        g_relays = static_cast<std::uint8_t*>(VirtualAlloc(nullptr, 4096, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
        g_relaysUsed = 0;
        if (g_relays == nullptr) {
          return nullptr;
        }
      }
      std::uint8_t* relay = g_relays + g_relaysUsed;
      relay[0] = 0xFF;
      relay[1] = 0x25;
      std::memcpy(relay + 2, &head, sizeof(head));
      g_relaysUsed += size;
      return relay;
    }

    // MinHook patches the function once, to `relay` (jmp [head]); each hook becomes the new head and gets the
    // previous one as its original. The patch is queued: MinHook stops every thread of the process for each patch it
    // applies, which takes longer than everything else a start does, so ApplyHooks applies a batch at once.
    bool Chain(void* target, const void* detour, void** original, const char* plugin) {
      if (target == nullptr || detour == nullptr || original == nullptr) {
        Log("%s: Hook(%p): needs a target, a detour and somewhere to store the original", plugin, target);
        return false;
      }
      auto chain = g_hooks.find(target);
      if (chain == g_hooks.end()) {
        static const MH_STATUS initialized = MH_Initialize();
        if (initialized != MH_OK) {
          Log("%s: Hook(%p): MinHook failed to initialize: %s", plugin, target, MH_StatusToString(initialized));
          return false;
        }
        chain = g_hooks.emplace(target, HookChain{nullptr, detour, nullptr, {}}).first;
        chain->second.relay = NewRelay(&chain->second.head);
        MH_STATUS status =
          chain->second.relay != nullptr ? MH_CreateHook(target, chain->second.relay, &chain->second.trampoline) : MH_ERROR_MEMORY_ALLOC;
        if (status == MH_OK) {
          status = MH_QueueEnableHook(target);
        }
        if (status != MH_OK) {
          Log("%s: Hook(%p): %s", plugin, target, MH_StatusToString(status));
          MH_RemoveHook(target);
          g_hooks.erase(chain);
          return false;
        }
        *original = chain->second.trampoline;
      } else {
        *original = const_cast<void*>(chain->second.head);
        chain->second.head = detour;
      }
      chain->second.order = std::string(plugin) + " -> " + chain->second.order;
      Log("%s: hooked %p (calls run %soriginal)", plugin, target, chain->second.order.c_str());
      return true;
    }

    void* Resolve(const char* decorated) {
      return SymbolAddress(decorated);
    }

    bool Hook(void* target, const void* detour, void** original, const char* plugin) {
      if (const auto owner = g_replaced.find(target); owner != g_replaced.end()) {
        Log("%s: Hook(%p): already replaced by %s, which never calls the original", plugin, target, owner->second.c_str());
        return false;
      }
      return Chain(target, detour, original, plugin);
    }

    bool Replace(void* target, const void* replacement, const char* plugin) {
      if (g_replaced.find(target) != g_replaced.end() || g_hooks.find(target) != g_hooks.end()) {
        Log("%s: Replace(%p): already replaced or hooked", plugin, target);
        return false;
      }
      void* unused;
      if (!Chain(target, replacement, &unused, plugin)) {
        return false;
      }
      g_replaced[target] = plugin;
      return true;
    }

    bool HookSystem(const char* module, const char* function, const void* detour, void** original, const char* plugin) {
      const HMODULE handle = module != nullptr ? GetModuleHandleA(module) : nullptr;
      void* target = handle != nullptr ? reinterpret_cast<void*>(GetProcAddress(handle, function)) : nullptr;
      if (target == nullptr) {
        Log("%s: HookSystem(%s!%s): not exported by a loaded module", plugin, module != nullptr ? module : "(null)",
            function != nullptr ? function : "(null)");
        return false;
      }
      return Chain(target, detour, original, plugin);
    }

    void HostLog(const char* format, ...) {
      va_list arguments;
      va_start(arguments, format);
      LogV(format, arguments);
      va_end(arguments);
    }

    const std::vector<std::string>* Setting(const char* plugin, const char* key) {
      const auto entry = g_settings.find(std::string(plugin) + "\t" + key);
      if (entry == g_settings.end()) {
        Log("%s: no setting %s in the preview's settings.txt", plugin, key);
        return nullptr;
      }
      return &entry->second;
    }

    const char* SettingString(const char* plugin, const char* key) {
      const std::vector<std::string>* values = Setting(plugin, key);
      return values != nullptr && !values->empty() ? values->front().c_str() : "";
    }

    bool SettingBool(const char* plugin, const char* key) {
      return std::strcmp(SettingString(plugin, key), "true") == 0;
    }

    long long SettingInt(const char* plugin, const char* key) {
      return std::strtoll(SettingString(plugin, key), nullptr, 10);
    }

    double SettingFloat(const char* plugin, const char* key) {
      return std::strtod(SettingString(plugin, key), nullptr);
    }

    int SettingCount(const char* plugin, const char* key) {
      const std::vector<std::string>* values = Setting(plugin, key);
      return values != nullptr ? static_cast<int>(values->size()) : 0;
    }

    const char* SettingItem(const char* plugin, const char* key, int index) {
      const std::vector<std::string>* values = Setting(plugin, key);
      return values != nullptr && index >= 0 && index < static_cast<int>(values->size()) ? (*values)[index].c_str() : "";
    }

    long long SettingItemInt(const char* plugin, const char* key, int index) {
      return std::strtoll(SettingItem(plugin, key, index), nullptr, 10);
    }

    const char* PluginVersion(const char* name) {
      const auto loaded = g_loaded.find(name);
      return loaded != g_loaded.end() && loaded->second ? SettingString(name, "@version") : nullptr;
    }

    const char* PluginStatus() {
      return "";
    }

    void ReadSettings() {
      FILE* file = std::fopen((g_options.stateDir + "\\settings.txt").c_str(), "rb");
      if (file == nullptr) {
        Log("preview: no settings.txt in %s", g_options.stateDir.c_str());
        return;
      }
      char line[4096];
      while (std::fgets(line, sizeof(line), file) != nullptr) {
        std::string text = line;
        while (!text.empty() && (text.back() == '\n' || text.back() == '\r')) {
          text.pop_back();
        }
        const std::size_t value = text.find('\t', text.find('\t') + 1);
        if (value == std::string::npos) {
          continue;
        }
        std::vector<std::string>& values = g_settings[text.substr(0, value)];
        // An empty list is written as one line with the element "\x01".
        if (text.compare(value + 1, std::string::npos, "\x01") != 0) {
          values.push_back(text.substr(value + 1));
        }
      }
      std::fclose(file);
    }

    const RoHostApi g_api = {RoHostApiVersion, &Resolve,     &Replace,     &HostLog,      &PluginVersion, &PluginStatus,  &Hook,          &HookSystem,
                             &SettingBool,     &SettingInt,  &SettingFloat, &SettingString, &SettingCount,  &SettingItem,   &SettingItemInt};
  }

  void ApplyHooks() {
    const MH_STATUS status = MH_ApplyQueued();
    if (status != MH_OK && status != MH_ERROR_NOT_INITIALIZED) {
      Log("preview: the queued hooks were not applied: %s", MH_StatusToString(status));
    }
  }

  bool StandInAt(void* target, const void* replacement, void** original) {
    return Chain(target, replacement, original, "preview");
  }

  bool StartPlugins() {
    ReadSettings();
    bool all = true;
    for (const PreviewPlugin* plugin = g_previewPlugins; plugin->name != nullptr; ++plugin) {
      const bool loaded = plugin->init(&g_api);
      g_loaded[plugin->name] = loaded;
      if (!loaded) {
        Log("%s: RoPlugin_Init returned false: the plugin is off, as in the game", plugin->name);
        all = false;
      }
    }
    // As in the game, where RoPlugin_Init runs before any of the game's code: every hook is in place before the
    // first call of a hooked function.
    ApplyHooks();
    return all;
  }
}
