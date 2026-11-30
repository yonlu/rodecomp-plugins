// The four talent packets of Projeto Yufa's server, ids the game does not have. Their layouts, the result codes and
// when each is sent are in section 3 of the server's doc/talent_system.md. A server without them (stock rAthena)
// closes the connection of a client that sends one: this plugin is for a server that has them.
//
// Hooks:
// - CConnection::Send (every packet the game sends). After the game's CZ_NOTIFY_ACTORINIT (a map finished loading,
//   CGameMode::InitializeState) the detour sends CZ_TALENT_INFO_REQ through the same function, so the game's packet
//   id obfuscation counts it like any other packet. The server sends no talent packet on a connection until it has
//   read one, and drops one that arrives while the map is loading; an answer to Apply still awaited then is given
//   up. After a CZ_ENTER, CZ_ENTER2 or CZ_ENTER3 (the game enters a map server: a login, another character, a move
//   to another map server) the state is forgotten: the connection is new and the server silent again.
// - CConnection::ReadPacket(output, bytes, lengths), which only CGameMode::ProcessIncomingPackets calls. Before the
//   first packet is split off the stream, the lengths of the two packets the server sends are added to the game's
//   own table (PacketLengths::Register): an id the table lacks is split as a variable-length packet, which the
//   5-byte ZC_TALENT_APPLY_ACK is not. After the game has read a packet, the detour takes ZC_TALENT_INFO and
//   ZC_TALENT_APPLY_ACK for itself and rewrites the packet id to ZC_PING_LIVE, which the game's packet switch
//   ignores: for an id it has no case for, the switch empties the whole receive buffer (CConnection::ResetQueue)
//   and loses every packet the server sent after it.
#include "TalentNet.h"

#include "RoPlugin.h"
#include "TalentData.h"

#include "Network/Connection/Connection.h"
#include "Network/Packets/PacketId.h"
#include "Network/Packets/PacketLengths.h"

#include <cstdint>
#include <cstring>
#include <vector>

namespace net {
  namespace {
    constexpr const char* kName = "TalentTree";

    constexpr std::uint16_t kTalentInfo = 0x0e00;
    constexpr std::uint16_t kTalentApply = 0x0e01;
    constexpr std::uint16_t kTalentApplyAck = 0x0e02;
    constexpr std::uint16_t kTalentInfoRequest = 0x0e03;

#pragma pack(push, 1)
    struct RankEntry {
      /* 0000 */ std::uint16_t talentId;
      /* 0002 */ std::uint8_t rank;
    };

    // ZC_TALENT_INFO, followed by `count` RankEntry.
    struct TalentInfo {
      /* 0000 */ std::uint16_t packetType;
      /* 0002 */ std::uint16_t packetLength;
      /* 0004 */ std::uint16_t lineId;
      /* 0006 */ std::uint16_t pointsEarned;
      /* 0008 */ std::uint16_t pointsSpent;
      /* 000A */ std::uint16_t count;
    };

    // CZ_TALENT_APPLY, followed by `count` RankEntry: each talent once, with the rank it is to end at.
    struct TalentApply {
      /* 0000 */ std::uint16_t packetType;
      /* 0002 */ std::uint16_t packetLength;
      /* 0004 */ std::uint16_t count;
    };

    struct TalentApplyAck {
      /* 0000 */ std::uint16_t packetType;
      /* 0002 */ std::uint8_t result;
      /* 0003 */ std::uint16_t talentId;
    };

    struct TalentInfoRequest {
      /* 0000 */ std::uint16_t packetType;
    };
#pragma pack(pop)
    static_assert(sizeof(RankEntry) == 3);
    static_assert(sizeof(TalentInfo) == 12);
    static_assert(sizeof(TalentApply) == 6);
    static_assert(sizeof(TalentApplyAck) == 5);
    static_assert(sizeof(TalentInfoRequest) == 2);

    void (*g_log)(const char* format, ...);
    Listener g_listener;
    // Whether the game's table has the lengths of the two packets received: without them they cannot be told apart
    // from the stream, and are left alone.
    bool g_lengthsKnown;

    bool (CConnection::*g_send)(int, const void*);
    bool (CConnection::*g_readPacket)(void*, unsigned short*, const PacketLengths&);

    // Once, when the game is about to split its first packet off the stream of a map server.
    void RegisterLengths() {
      static bool done;
      if (done) {
        return;
      }
      done = true;
      // Variable length (-1) with the header as its shortest, and a fixed length; neither is recorded in a replay
      // on its own account.
      g_packetLengths.Register(kTalentInfo, -1, sizeof(TalentInfo), 0);
      g_packetLengths.Register(kTalentApplyAck, sizeof(TalentApplyAck), sizeof(TalentApplyAck), 0);
      // Register leaves an id the table already has as it is.
      const PacketLengthResult info = g_packetLengths.Lookup(kTalentInfo);
      const PacketLengthResult ack = g_packetLengths.Lookup(kTalentApplyAck);
      g_lengthsKnown = info.kind == 0 && ack.kind == 1 && ack.length == sizeof(TalentApplyAck);
      if (g_lengthsKnown) {
        g_log("%s: packet lengths added to the game's table: 0x%04x variable, 0x%04x %d bytes", kName, kTalentInfo, kTalentApplyAck,
              ack.length);
      } else {
        g_log("%s: the game already uses packet 0x%04x or 0x%04x with another length, the server's talents cannot be read", kName,
              kTalentInfo, kTalentApplyAck);
      }
    }

    void LogOnce(bool& logged, const char* what, unsigned size) {
      if (!logged) {
        logged = true;
        g_log("%s: a %s packet of %u bytes does not have the layout this plugin knows, ignored (logged once)", kName, what, size);
      }
    }

    void ReceiveInfo(const unsigned char* packet, unsigned size) {
      static bool malformed;
      TalentInfo header;
      if (size < sizeof(header)) {
        LogOnce(malformed, "ZC_TALENT_INFO", size);
        return;
      }
      std::memcpy(&header, packet, sizeof(header));
      if (header.packetLength != size || size != sizeof(header) + header.count * sizeof(RankEntry)) {
        LogOnce(malformed, "ZC_TALENT_INFO", size);
        return;
      }
      std::vector<talents::Entry> entries(header.count);
      for (unsigned index = 0; index < header.count; ++index) {
        RankEntry entry;
        std::memcpy(&entry, packet + sizeof(header) + index * sizeof(entry), sizeof(entry));
        entries[index] = {entry.talentId, entry.rank};
      }
      const talents::Update update =
        talents::SetState(header.lineId, header.pointsEarned, header.pointsSpent, entries.data(), static_cast<int>(entries.size()));
      g_log("%s: talents received: line %u, %u point(s) earned, %u spent, %u talent(s) with a rank", kName, header.lineId,
            header.pointsEarned, header.pointsSpent, header.count);
      if (header.lineId != 0 && talents::GetState() == talents::State::UnknownLine) {
        g_log("%s: this plugin has no trees for line %u, the window shows none", kName, header.lineId);
      } else if (update.unknownTalents > 0) {
        g_log("%s: %d of those talents are not in this plugin's trees and are not shown", kName, update.unknownTalents);
      }
      g_listener.stateChanged(update.treesChanged);
    }

    void ReceiveApplyAck(const unsigned char* packet, unsigned size) {
      static bool malformed;
      TalentApplyAck ack;
      if (size != sizeof(ack)) {
        LogOnce(malformed, "ZC_TALENT_APPLY_ACK", size);
        return;
      }
      std::memcpy(&ack, packet, sizeof(ack));
      g_log("%s: the server answered Apply: result %u, talent %u", kName, ack.result, ack.talentId);
      talents::SetWaiting(false);
      if (ack.result != 0) {
        g_listener.applyRefused(ack.result, ack.talentId);
      }
      g_listener.stateChanged(false);
    }

    struct ConnectionHook : CConnection {
      bool SendDetour(int bytes, const void* data) {
        // Send obfuscates the id in the caller's buffer.
        std::uint16_t id = 0;
        if (bytes >= static_cast<int>(sizeof(id)) && data != nullptr) {
          std::memcpy(&id, data, sizeof(id));
        }
        const bool sent = (this->*g_send)(bytes, data);
        switch (id) {
        case ID_CZ_ENTER:
        case ID_CZ_ENTER2:
        case ID_CZ_ENTER3:
          if (talents::Forget()) {
            g_listener.stateChanged(true);
          }
          break;
        case ID_CZ_NOTIFY_ACTORINIT: {
          if (talents::Waiting()) {
            talents::SetWaiting(false);
            g_listener.stateChanged(false);
          }
          TalentInfoRequest request = {kTalentInfoRequest};
          this->Send(sizeof(request), &request);
          break;
        }
        }
        return sent;
      }

      bool ReadPacketDetour(void* output, unsigned short* bytes, const PacketLengths& lengths) {
        RegisterLengths();
        unsigned short size = 0;
        if (!(this->*g_readPacket)(output, &size, lengths)) {
          return false;
        }
        if (bytes != nullptr) {
          *bytes = size;
        }
        std::uint16_t id = 0;
        if (g_lengthsKnown && size >= sizeof(id)) {
          std::memcpy(&id, output, sizeof(id));
          if (id == kTalentInfo || id == kTalentApplyAck) {
            if (id == kTalentInfo) {
              ReceiveInfo(static_cast<const unsigned char*>(output), size);
            } else {
              ReceiveApplyAck(static_cast<const unsigned char*>(output), size);
            }
            const std::uint16_t ignored = ID_ZC_PING_LIVE;
            std::memcpy(output, &ignored, sizeof(ignored));
          }
        }
        return true;
      }
    };
  }

  bool Install(const RoHostApi* host, const Listener& listener) {
    g_log = host->Log;
    g_listener = listener;
    return ro::Hook(host, &CConnection::Send, &ConnectionHook::SendDetour, g_send, kName) &&
           ro::Hook(host, static_cast<bool (CConnection::*)(void*, unsigned short*, const PacketLengths&)>(&CConnection::ReadPacket),
                    &ConnectionHook::ReadPacketDetour, g_readPacket, kName);
  }

  bool Apply() {
    talents::Entry entries[talents::kMaxEntries];
    const int count = talents::Waiting() ? 0 : talents::PlannedEntries(entries);
    if (count == 0) {
      return false;
    }
    unsigned char packet[sizeof(TalentApply) + talents::kMaxEntries * sizeof(RankEntry)];
    const TalentApply header = {kTalentApply, static_cast<std::uint16_t>(sizeof(TalentApply) + count * sizeof(RankEntry)),
                                static_cast<std::uint16_t>(count)};
    std::memcpy(packet, &header, sizeof(header));
    for (int index = 0; index < count; ++index) {
      const RankEntry entry = {static_cast<std::uint16_t>(entries[index].id), static_cast<std::uint8_t>(entries[index].rank)};
      std::memcpy(packet + sizeof(header) + index * sizeof(entry), &entry, sizeof(entry));
    }
    talents::SetWaiting(true);
    GetRagConnection().Send(header.packetLength, packet);
    g_log("%s: %d planned talent(s) sent to the server", kName, count);
    return true;
  }
}
