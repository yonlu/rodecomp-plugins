#include "RainOcclusion.h"

#include "ModelTriangles.h"
#include "Settings.h"
#include "Shadows.h"
#include "SpriteInterpolation.h"

#include "RoPlugin.h"

#include "Contents/Ground/GroundGeometry.h"
#include "Contents/World/World.h"
#include "Resource/World/TerrainResource.h"
#include "Yufa/Seamless/Seamless.h"

#include <algorithm>
#include <cfloat>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <unordered_map>
#include <vector>

namespace enhanced {
  namespace {
    constexpr int kTexelsPerCell = 4;  // a ground cell is 10 units: 2.5 units per texel, about 6 cm
    constexpr int kMaxSeamlessNeighbors = 8;
    constexpr std::chrono::microseconds kRainBuildBudget{1500};

    struct MapHeightCache {
      std::uint64_t token = 0;
      const GroundGeometry* ground = nullptr;
      const C3dAttr* terrain = nullptr;
      int columns = 0, rows = 0;               // ground cells
      int width = 0, height = 0;               // texels
      float originX = 0.0f, originZ = 0.0f;    // world position of texel (0, 0)'s corner
      float texel = 1.0f;
      bool water = false;
      int built = 0;                           // world.models[0, built) are in the map
      std::vector<float> heights;              // highest model surface per texel (smallest y); FLT_MAX: none
    };

    struct State {
      std::unordered_map<std::uint64_t, MapHeightCache> maps;
      std::uint64_t currentKey = 0;
      std::vector<vector3d> scratch;
    } g_state;

    void (CWorld::*g_onExitFrame)();

    std::uint64_t RainKey(const GroundGeometry* ground, std::uint64_t seamlessToken) {
      if (seamlessToken != 0) return seamlessToken;
      return (1ULL << 63) | static_cast<std::uint64_t>(reinterpret_cast<std::uintptr_t>(ground));
    }

    // Lowers the texels under one triangle to its surface (top-down rasterisation, sampled at texel centres).
    void AddTriangle(MapHeightCache& s, const vector3d& a, const vector3d& b, const vector3d& c) {
      const float inv = 1.0f / s.texel;
      const float ax = (a.x - s.originX) * inv, az = (a.z - s.originZ) * inv;
      const float bx = (b.x - s.originX) * inv, bz = (b.z - s.originZ) * inv;
      const float cx = (c.x - s.originX) * inv, cz = (c.z - s.originZ) * inv;
      const float area = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
      if (std::fabs(area) < 1e-4f) return;  // a wall seen from above: no area, the roof over it covers it
      const int x0 = std::max(0, static_cast<int>(std::floor(std::min({ax, bx, cx}) - 0.5f)));
      const int z0 = std::max(0, static_cast<int>(std::floor(std::min({az, bz, cz}) - 0.5f)));
      const int x1 = std::min(s.width - 1, static_cast<int>(std::ceil(std::max({ax, bx, cx}) - 0.5f)));
      const int z1 = std::min(s.height - 1, static_cast<int>(std::ceil(std::max({az, bz, cz}) - 0.5f)));
      const float scale = 1.0f / area;
      for (int z = z0; z <= z1; ++z) {
        const float pz = z + 0.5f;
        float* row = &s.heights[static_cast<std::size_t>(z) * s.width];
        for (int x = x0; x <= x1; ++x) {
          const float px = x + 0.5f;
          const float wa = ((bx - px) * (cz - pz) - (bz - pz) * (cx - px)) * scale;
          const float wb = ((cx - px) * (az - pz) - (cz - pz) * (ax - px)) * scale;
          const float wc = 1.0f - wa - wb;
          if (wa < 0.0f || wb < 0.0f || wc < 0.0f) continue;
          const float y = wa * a.y + wb * b.y + wc * c.y;
          if (y < row[x]) row[x] = y;
        }
      }
    }

    void AddModel(MapHeightCache& s, C3dActor& model) {
      VisitModelFaces(model, g_state.scratch, [&](const C3dNode&, int, const vector3d& a, const vector3d& b, const vector3d& c) { AddTriangle(s, a, b, c); });
    }

    MapHeightCache* EnsureRainCache(CWorld& world, std::uint64_t token, std::chrono::microseconds budget) {
      const GroundGeometry* ground = world.ground;
      if (!ground || !world.terrain || ground->width <= 0 || ground->height <= 0) return nullptr;
      MapHeightCache& s = g_state.maps[token];
      if (s.token != token || s.ground != ground) {
        s = MapHeightCache{};
        s.token = token;
        s.ground = ground;
        s.columns = ground->width;
        s.rows = ground->height;
        s.width = s.columns * kTexelsPerCell;
        s.height = s.rows * kTexelsPerCell;
        s.texel = ground->cellSize / kTexelsPerCell;
        // GroundBase::SpatialCell: column = floor(x / cellSize) + width / 2.
        s.originX = -static_cast<float>(s.columns / 2) * ground->cellSize;
        s.originZ = -static_cast<float>(s.rows / 2) * ground->cellSize;
        // GroundGeometry::WaterLevel divides by these.
        s.water = ground->waterColumns > 0 && ground->waterRows > 0 && s.columns >= ground->waterColumns && s.rows >= ground->waterRows;
        s.heights.assign(static_cast<std::size_t>(s.width) * s.height, FLT_MAX);
        s.built = 0;
      }
      s.terrain = world.terrain;
      const int published = std::min(world.published, static_cast<int>(world.models.size()));
      if (s.built < published) {
        const auto start = std::chrono::steady_clock::now();
        for (; s.built < published; ++s.built) {
          if (C3dActor* model = world.models[s.built]) AddModel(s, *model);
          if (budget.count() > 0 && std::chrono::steady_clock::now() - start >= budget) {
            ++s.built;
            break;
          }
        }
      }
      return &s;
    }

    bool SampleRainMap(const MapHeightCache& s, float x, float z, RainHit& hit) {
      const float fx = (x - s.originX) / s.texel, fz = (z - s.originZ) / s.texel;
      if (fx < 0.0f || fz < 0.0f || fx >= static_cast<float>(s.width) || fz >= static_cast<float>(s.height)) return false;
      const int tx = static_cast<int>(fx), tz = static_cast<int>(fz);
      hit.height = s.terrain->Height(x, z);
      hit.surface = Surface::Ground;
      if (s.water) {
        // The game draws water over a cell whose ground is below the water level (BuildWaterPrimitive).
        const int column = tx / kTexelsPerCell, row = tz / kTexelsPerCell;
        const std::size_t index = static_cast<std::size_t>(column) + static_cast<std::size_t>(row) * s.columns;
        if (index < s.ground->cells.size() && s.ground->cells[index].top) {
          const float level = s.ground->WaterLevel(column, row);
          if (hit.height > level) hit = {level, Surface::Water};
        }
      }
      const float model = s.heights[static_cast<std::size_t>(tz) * s.width + tx];
      if (model < hit.height) hit = {model, Surface::Model};
      return true;
    }

    struct WorldHook : CWorld {
      // The map is being unloaded: its ground and models are about to be deleted.
      void OnExitFrameDetour() {
        g_state.maps.clear();
        g_state.currentKey = 0;
        ForgetShadowWorld();
        ForgetSpriteInterpolation();
        (this->*g_onExitFrame)();
      }
    };
  }

  bool InstallRainOcclusion(const RoHostApi* host) {
    return ro::Hook(host, &CWorld::OnExitFrame, &WorldHook::OnExitFrameDetour, g_onExitFrame, kName);
  }

  void PrepareRainOcclusion(CWorld& world) {
    const GroundGeometry* ground = world.ground;
    if (!ground || !world.terrain || ground->width <= 0 || ground->height <= 0) {
      g_state.currentKey = 0;
      return;
    }
    const std::uint64_t key = RainKey(ground, seamless::GroundToken(ground));
    g_state.currentKey = key;
    EnsureRainCache(world, key, kRainBuildBudget);

    seamless::NeighborView neighbors[kMaxSeamlessNeighbors];
    const int count = seamless::NeighborViews(neighbors, kMaxSeamlessNeighbors);
    for (int i = 0; i < count; ++i) {
      const seamless::NeighborView& n = neighbors[i];
      if (!n.world || !n.world->ground) continue;
      const std::uint64_t nKey = RainKey(n.world->ground, n.token);
      auto found = g_state.maps.find(nKey);
      const int nPub = std::min(n.world->published, static_cast<int>(n.world->models.size()));
      if (found == g_state.maps.end() || found->second.built < nPub) {
        EnsureRainCache(*n.world, nKey, kRainBuildBudget);
        break;
      }
    }

    for (auto it = g_state.maps.begin(); it != g_state.maps.end();) {
      const bool live = it->first == key || (it->second.ground && seamless::GroundToken(it->second.ground) == it->first);
      it = live ? std::next(it) : g_state.maps.erase(it);
    }
  }

  RainHit RainSurface(float x, float z) {
    RainHit hit{0.0f, Surface::Ground};
    auto found = g_state.maps.find(g_state.currentKey);
    if (found == g_state.maps.end() || !found->second.ground) return hit;
    if (SampleRainMap(found->second, x, z, hit)) return hit;

    seamless::NeighborView neighbors[kMaxSeamlessNeighbors];
    const int count = seamless::NeighborViews(neighbors, kMaxSeamlessNeighbors);
    for (int i = 0; i < count; ++i) {
      const seamless::NeighborView& n = neighbors[i];
      if (!n.world || !n.world->ground) continue;
      auto nFound = g_state.maps.find(RainKey(n.world->ground, n.token));
      if (nFound != g_state.maps.end() && SampleRainMap(nFound->second, x - n.shift[0], z - n.shift[2], hit)) {
        hit.height += n.shift[1];
        return hit;
      }
    }
    hit.height = found->second.terrain->Height(x, z);
    return hit;
  }
}
