// Gravity's file check for archive reads. PakRegistry::ReadArchive passes every file it extracts from a GRF to
// CGGHashMgr::VerifyBuffer, which looks the name and content up in RagHash.dat (Gravity's list of its own files): a
// name that is listed with another content sets the GameGuard error "The client file has been tampered with ( 0 )",
// which closes the client. A private server's GRFs replace listed files, and an older data.grf holds older versions
// of them, so both trip it.
// - CGGHashMgr::VerifyBuffer: the detour accepts every archive file. With LogDifferences it still asks CGGHash (under
//   the manager's lock, as the original does) and logs the names that differ, once each.
// - CGGHashMgr::VerifyPendingFiles: the original checks g_session.skyMapNames with CGGHash::VerifyFile and sets the
//   same error; the detour only empties the list, as the original does when it is done.
// Loose files (CGGHashMgr::VerifyFile) are ReadDataFolderFirst's.
#include "RoPlugin.h"

#include "Client/Session/Session.h"
#include "Utility/Hash/GGHashMgr.h"

#include <set>
#include <string>

namespace {
  constexpr const char* kName = "SkipFileCheck";
  constexpr std::size_t kMaxLogged = 200;

  const RoHostApi* g_host;
  bool g_log;
  std::set<std::string>* g_logged;

  bool (CGGHashMgr::*g_verifyBuffer)(const char*, const unsigned char*, unsigned int);
  void (CGGHashMgr::*g_verifyPending)();

  struct HashMgrHook : CGGHashMgr {
    bool VerifyBufferDetour(const char* name, const unsigned char* buf, unsigned int size) {
      if (g_log && name && this->m_hash) {
        EnterCriticalSection(&this->m_lock);
        const bool same = this->m_hash->VerifyBuffer(name, buf, size) != 0;
        if (!same) {
          if (!g_logged) {
            g_logged = new std::set<std::string>;
          }
          if (g_logged->size() < kMaxLogged && g_logged->insert(name).second) {
            g_host->Log("%s: accepted %s (differs from RagHash.dat, error %lu)", kName, name, this->m_hash->GetError());
          }
        }
        LeaveCriticalSection(&this->m_lock);
      }
      return true;
    }

    void VerifyPendingFilesDetour() {
      EnterCriticalSection(&this->m_lock);
      g_session.skyMapNames.clear();
      LeaveCriticalSection(&this->m_lock);
    }
  };
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  if (host->version < 6) {
    host->Log("%s: needs RoPluginHost API 6 for settings, found %u", kName, host->version);
    return false;
  }
  g_host = host;
  g_log = host->SettingBool(kName, "LogDifferences");
  return ro::Hook(host, &CGGHashMgr::VerifyBuffer, &HashMgrHook::VerifyBufferDetour, g_verifyBuffer, kName) &&
         ro::Hook(host, &CGGHashMgr::VerifyPendingFiles, &HashMgrHook::VerifyPendingFilesDetour, g_verifyPending, kName);
}
