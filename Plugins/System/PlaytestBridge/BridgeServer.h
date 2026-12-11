// Minimal localhost-only HTTP/1.1 server for PlaytestBridge.
// Accepts connections on a worker thread and marshals each request onto the game's main loop.
#ifndef RAGEXE_PLUGIN_PLAYTESTBRIDGE_BRIDGESERVER_H
#define RAGEXE_PLUGIN_PLAYTESTBRIDGE_BRIDGESERVER_H

#include <atomic>
#include <cstdint>
#include <string>

struct RoHostApi;

namespace playtest {
  struct HttpRequest {
    std::string method;
    std::string path;
    std::string query;
    std::string body;
    std::string requestId;
  };

  struct HttpResponse {
    int status = 200;
    std::string contentType = "application/json; charset=utf-8";
    std::string body;
  };

  using MainThreadHandler = void (*)(const HttpRequest& req, HttpResponse& resp);

  // Called once on the main game thread on the first frame tick.
  bool StartServer(int port, const RoHostApi* host);

  // Called each frame on the main game thread to execute any pending HTTP requests safely.
  // When allowScreenshot is false, GET /screenshot requests stay queued until the render hook runs.
  void DrainPendingRequests(MainThreadHandler handler, bool allowScreenshot = true);

  // True if a GET /screenshot request is currently waiting in the queue.
  bool HasPendingScreenshot();

  // Updates lightweight health metrics readable from the worker thread even while loading.
  void UpdateHealthSnapshot(const char* mode, std::uint64_t frame);

  int BoundPort();
}

#endif
