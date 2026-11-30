// The talent packets between the game and the server (section 3 of the server's doc/talent_system.md): asks for the
// character's talents after every map load, hands the state the server sends to TalentData.h, and sends the planned
// ranks. TalentNet.cpp says which functions of the game it hooks for that.
#ifndef RODECOMP_PLUGINS_TALENTTREE_TALENTNET_H
#define RODECOMP_PLUGINS_TALENTTREE_TALENTNET_H

struct RoHostApi;

namespace net {
  struct Listener {
    // TalentData.h's state changed: a state arrived from the server, the connection to it is new, or an answer to
    // Apply is no longer awaited. `trees` when the trees shown, or the reason none is, changed with it.
    void (*stateChanged)(bool trees);
    // The server refused the planned ranks: ZC_TALENT_APPLY_ACK's result (1 or more, as the server's document
    // numbers them) and the talent it names, or 0 when it names none.
    void (*applyRefused)(int result, int talentId);
  };

  // Installs the hooks, from RoPlugin_Init. False when one could not be installed.
  bool Install(const RoHostApi* host, const Listener& listener);

  // Sends the planned ranks to the server and awaits its answer (talents::Waiting). False when nothing is planned or
  // an answer is already awaited.
  bool Apply();
}

#endif
