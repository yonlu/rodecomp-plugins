// The licence agreement of the login mode. CLoginMode::OnChangeState(LOGIN_STATE_LICENSE) opens WID_SAYDIALOGWND with
// the licence text and an Agree button that sends LMM_GOTOSELECTACCOUNT, which asks for LOGIN_STATE_SELECT_ACCOUNT.
// The detour runs the original with LOGIN_STATE_SELECT_ACCOUNT instead, so the licence window is never created; the
// warning state and every other state are passed through. This is what WARP's HideLicense did by pointing the
// licence case of the switch at the select-account case.
#include "RoPlugin.h"

#include "Client/Mode/CLoginMode.h"

namespace {
  constexpr const char* kName = "SkipLicense";

  void (CLoginMode::*g_onChangeState)(int);

  struct LoginModeHook : CLoginMode {
    void OnChangeStateDetour(int value) {
      (this->*g_onChangeState)(value == LOGIN_STATE_LICENSE ? LOGIN_STATE_SELECT_ACCOUNT : value);
    }
  };
}

RO_PLUGIN_EXPORT bool RoPlugin_Init(const RoHostApi* host) {
  return ro::HookVirtual(host, "?OnChangeState@CLoginMode@@UAEXH@Z", &LoginModeHook::OnChangeStateDetour, g_onChangeState,
                         kName);
}
