#include "BridgeServer.h"
#include "BridgeCommon.h"
#include "RoPlugin.h"

#include <winsock2.h>
#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <jsoncons/json.hpp>

namespace playtest {
  namespace {
    struct PendingCall {
      HttpRequest request;
      HttpResponse response;
      HANDLE doneEvent = nullptr;
      bool completed = false;
    };

    CRITICAL_SECTION g_queueLock;
    bool g_lockReady = false;
    std::deque<PendingCall*> g_queue;

    struct CachedReply {
      std::string requestId;
      HttpResponse response;
    };
    constexpr std::size_t kMaxCachedReplies = 32;
    std::deque<CachedReply> g_replyCache;

    SOCKET g_listenSocket = INVALID_SOCKET;
    HANDLE g_thread = nullptr;
    int g_boundPort = 0;
    const RoHostApi* g_host = nullptr;

    std::atomic<std::uint64_t> g_healthFrame{0};
    std::atomic<const char*> g_healthMode{"starting"};

    constexpr DWORD kRequestTimeoutMs = 15000;
    constexpr std::size_t kMaxRequestBytes = 1024 * 1024;

    const char* StatusReason(int status) {
      switch (status) {
        case 200: return "OK";
        case 400: return "Bad Request";
        case 404: return "Not Found";
        case 405: return "Method Not Allowed";
        case 500: return "Internal Server Error";
        case 503: return "Service Unavailable";
        case 504: return "Gateway Timeout";
        default: return "OK";
      }
    }

    bool SendAll(SOCKET sock, const char* data, std::size_t len) {
      std::size_t sent = 0;
      while (sent < len) {
        const std::size_t remain = len - sent;
        const int chunk = static_cast<int>(remain > 65536U ? 65536U : remain);
        const int n = ::send(sock, data + sent, chunk, 0);
        if (n <= 0) {
          return false;
        }
        sent += static_cast<std::size_t>(n);
      }
      return true;
    }

    void SendHttpResponse(SOCKET sock, const HttpResponse& resp) {
      char header[512];
      const int headerLen = std::snprintf(
        header, sizeof(header),
        "HTTP/1.1 %d %s\r\n"
        "Content-Type: %s\r\n"
        "Content-Length: %u\r\n"
        "Cache-Control: no-store\r\n"
        "Connection: close\r\n"
        "\r\n",
        resp.status, StatusReason(resp.status), resp.contentType.c_str(),
        static_cast<unsigned>(resp.body.size()));
      if (headerLen > 0) {
        SendAll(sock, header, static_cast<std::size_t>(headerLen));
      }
      if (!resp.body.empty()) {
        SendAll(sock, resp.body.data(), resp.body.size());
      }
    }

    bool ParseHttpRequest(SOCKET sock, HttpRequest& out) {
      std::string raw;
      raw.reserve(4096);
      char buf[4096];
      std::size_t headerEnd = std::string::npos;
      std::size_t contentLength = 0;

      while (raw.size() < kMaxRequestBytes) {
        const int n = ::recv(sock, buf, sizeof(buf), 0);
        if (n <= 0) {
          break;
        }
        raw.append(buf, static_cast<std::size_t>(n));
        if (headerEnd == std::string::npos) {
          headerEnd = raw.find("\r\n\r\n");
          if (headerEnd != std::string::npos) {
            // Find Content-Length (case-insensitive scan over header block).
            std::size_t pos = 0;
            while (pos < headerEnd) {
              std::size_t eol = raw.find("\r\n", pos);
              if (eol == std::string::npos || eol > headerEnd) {
                eol = headerEnd;
              }
              const std::size_t colon = raw.find(':', pos);
              if (colon != std::string::npos && colon < eol) {
                const std::size_t nameLen = colon - pos;
                if (nameLen == 14 && _strnicmp(raw.data() + pos, "Content-Length", 14) == 0) {
                  std::size_t valStart = colon + 1;
                  while (valStart < eol && (raw[valStart] == ' ' || raw[valStart] == '\t')) {
                    ++valStart;
                  }
                  const long parsed = std::strtol(raw.c_str() + valStart, nullptr, 10);
                  if (parsed > 0 && static_cast<std::size_t>(parsed) <= kMaxRequestBytes) {
                    contentLength = static_cast<std::size_t>(parsed);
                  }
                } else if (nameLen == 12 && _strnicmp(raw.data() + pos, "X-Request-Id", 12) == 0) {
                  std::size_t valStart = colon + 1;
                  while (valStart < eol && (raw[valStart] == ' ' || raw[valStart] == '\t')) {
                    ++valStart;
                  }
                  out.requestId = raw.substr(valStart, eol - valStart);
                }
              }
              pos = eol + 2;
            }
          }
        }
        if (headerEnd != std::string::npos && raw.size() >= headerEnd + 4 + contentLength) {
          break;
        }
      }

      if (headerEnd == std::string::npos) {
        return false;
      }

      const std::size_t firstEol = raw.find("\r\n");
      const std::string requestLine = raw.substr(0, firstEol == std::string::npos ? headerEnd : firstEol);
      const std::size_t sp1 = requestLine.find(' ');
      if (sp1 == std::string::npos) {
        return false;
      }
      const std::size_t sp2 = requestLine.find(' ', sp1 + 1);
      if (sp2 == std::string::npos) {
        return false;
      }
      out.method = requestLine.substr(0, sp1);
      const std::string target = requestLine.substr(sp1 + 1, sp2 - sp1 - 1);
      const std::size_t qm = target.find('?');
      if (qm == std::string::npos) {
        out.path = target;
        out.query.clear();
      } else {
        out.path = target.substr(0, qm);
        out.query = target.substr(qm + 1);
      }
      if (contentLength > 0 && raw.size() >= headerEnd + 4) {
        const std::size_t avail = raw.size() - (headerEnd + 4);
        const std::size_t take = avail < contentLength ? avail : contentLength;
        out.body.assign(raw.data() + headerEnd + 4, take);
      }
      return true;
    }

    void HandleClient(SOCKET clientSock) {
      DWORD timeoutMs = 15000;
      ::setsockopt(clientSock, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));
      ::setsockopt(clientSock, SOL_SOCKET, SO_SNDTIMEO, reinterpret_cast<const char*>(&timeoutMs), sizeof(timeoutMs));

      HttpRequest req;
      if (!ParseHttpRequest(clientSock, req)) {
        HttpResponse bad;
        bad.status = 400;
        bad.body = "{\"ok\":false,\"error\":\"malformed HTTP request\"}";
        SendHttpResponse(clientSock, bad);
        return;
      }

      // Fast path for /health: responds immediately without blocking on main game frame.
      if (req.method == "GET" && req.path == "/health") {
        jsoncons::json j;
        j["ok"] = true;
        j["pid"] = static_cast<std::uint32_t>(GetCurrentProcessId());
        j["port"] = g_boundPort;
        j["mode"] = g_healthMode.load();
        j["frame"] = g_healthFrame.load();
        HttpResponse resp;
        resp.status = 200;
        resp.body = j.to_string();
        SendHttpResponse(clientSock, resp);
        return;
      }

      // Return cached response if the client retried a request after a transient loopback reset.
      if (!req.requestId.empty()) {
        for (const auto& entry : g_replyCache) {
          if (entry.requestId == req.requestId) {
            SendHttpResponse(clientSock, entry.response);
            return;
          }
        }
      }

      const std::string reqId = req.requestId;
      PendingCall* call = new PendingCall();
      call->request = std::move(req);
      call->doneEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

      EnterCriticalSection(&g_queueLock);
      g_queue.push_back(call);
      LeaveCriticalSection(&g_queueLock);

      const DWORD waitResult = WaitForSingleObject(call->doneEvent, kRequestTimeoutMs);
      if (waitResult == WAIT_OBJECT_0) {
        if (!reqId.empty() && call->response.body.size() <= 65536U) {
          if (g_replyCache.size() >= kMaxCachedReplies) {
            g_replyCache.pop_front();
          }
          g_replyCache.push_back(CachedReply{reqId, call->response});
        }
        SendHttpResponse(clientSock, call->response);
        CloseHandle(call->doneEvent);
        delete call;
        return;
      }

      // Timed out waiting for the game loop: remove if still queued, otherwise wait briefly for completion.
      bool removed = false;
      EnterCriticalSection(&g_queueLock);
      for (auto it = g_queue.begin(); it != g_queue.end(); ++it) {
        if (*it == call) {
          g_queue.erase(it);
          removed = true;
          break;
        }
      }
      LeaveCriticalSection(&g_queueLock);

      if (!removed) {
        // Main thread already popped it; wait so we don't free it while in flight.
        WaitForSingleObject(call->doneEvent, 5000);
      }

      HttpResponse timeoutResp;
      timeoutResp.status = 504;
      timeoutResp.body = "{\"ok\":false,\"error\":\"timed out waiting for game frame\"}";
      SendHttpResponse(clientSock, timeoutResp);
      CloseHandle(call->doneEvent);
      delete call;
    }

    DWORD WINAPI ServerThreadMain(LPVOID) {
      while (g_listenSocket != INVALID_SOCKET) {
        sockaddr_in peer{};
        int peerLen = sizeof(peer);
        SOCKET client = ::accept(g_listenSocket, reinterpret_cast<sockaddr*>(&peer), &peerLen);
        if (client == INVALID_SOCKET) {
          Sleep(10);
          continue;
        }
        HandleClient(client);
        ::shutdown(client, SD_SEND);
        DWORD drainTimeout = 2000;
        ::setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, reinterpret_cast<const char*>(&drainTimeout), sizeof(drainTimeout));
        char drain[64];
        while (::recv(client, drain, sizeof(drain), 0) > 0) {}
        ::closesocket(client);
      }
      return 0;
    }
  }

  bool StartServer(int port, const RoHostApi* host) {
    g_host = host;
    if (!g_lockReady) {
      InitializeCriticalSection(&g_queueLock);
      g_lockReady = true;
    }
    WSADATA wsa{};
    if (::WSAStartup(MAKEWORD(2, 2), &wsa) != 0) {
      if (g_host) {
        g_host->Log("%s: WSAStartup failed", kName);
      }
      return false;
    }
    SOCKET s = ::socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (s == INVALID_SOCKET) {
      if (g_host) {
        g_host->Log("%s: socket() failed (%d)", kName, ::WSAGetLastError());
      }
      return false;
    }
    int reuse = 1;
    ::setsockopt(s, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&reuse), sizeof(reuse));

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = ::htonl(INADDR_LOOPBACK);
    addr.sin_port = ::htons(static_cast<u_short>(port));

    if (::bind(s, reinterpret_cast<const sockaddr*>(&addr), sizeof(addr)) == SOCKET_ERROR) {
      if (g_host) {
        g_host->Log("%s: bind(127.0.0.1:%d) failed (%d)", kName, port, ::WSAGetLastError());
      }
      ::closesocket(s);
      return false;
    }
    if (::listen(s, 8) == SOCKET_ERROR) {
      if (g_host) {
        g_host->Log("%s: listen(127.0.0.1:%d) failed (%d)", kName, port, ::WSAGetLastError());
      }
      ::closesocket(s);
      return false;
    }

    sockaddr_in bound{};
    int boundLen = sizeof(bound);
    if (::getsockname(s, reinterpret_cast<sockaddr*>(&bound), &boundLen) == 0) {
      g_boundPort = ::ntohs(bound.sin_port);
    } else {
      g_boundPort = port;
    }
    g_listenSocket = s;
    g_thread = CreateThread(nullptr, 0, ServerThreadMain, nullptr, 0, nullptr);
    if (!g_thread) {
      if (g_host) {
        g_host->Log("%s: CreateThread failed", kName);
      }
      ::closesocket(g_listenSocket);
      g_listenSocket = INVALID_SOCKET;
      return false;
    }
    if (g_host) {
      g_host->Log("%s: listening on http://127.0.0.1:%d", kName, g_boundPort);
    }
    return true;
  }

  void DrainPendingRequests(MainThreadHandler handler, bool allowScreenshot) {
    if (!g_lockReady) {
      return;
    }
    // Process up to 8 queued HTTP calls per frame so the game loop stays responsive.
    for (int processed = 0; processed < 8; ++processed) {
      PendingCall* call = nullptr;
      EnterCriticalSection(&g_queueLock);
      for (auto it = g_queue.begin(); it != g_queue.end(); ++it) {
        if (!allowScreenshot && (*it)->request.path == "/screenshot") {
          continue;
        }
        call = *it;
        g_queue.erase(it);
        break;
      }
      LeaveCriticalSection(&g_queueLock);
      if (!call) {
        break;
      }
      handler(call->request, call->response);
      call->completed = true;
      SetEvent(call->doneEvent);
    }
  }

  bool HasPendingScreenshot() {
    if (!g_lockReady) {
      return false;
    }
    bool found = false;
    EnterCriticalSection(&g_queueLock);
    for (const PendingCall* call : g_queue) {
      if (call && call->request.path == "/screenshot") {
        found = true;
        break;
      }
    }
    LeaveCriticalSection(&g_queueLock);
    return found;
  }

  void UpdateHealthSnapshot(const char* mode, std::uint64_t frame) {
    g_healthMode.store(mode);
    g_healthFrame.store(frame);
  }

  int BoundPort() {
    return g_boundPort;
  }
}
