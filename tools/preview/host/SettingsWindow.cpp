// What Projeto Yufa's settings window (rodecomp/Source/Yufa/Settings) needs of the game that a window preview does
// not start: the sound manager, the option table and the video devices. The functions below are the game's, defined
// here in place of the objects that define them (those would start DirectSound and Direct3D); the option table is
// the game's own, read from the client's GameSettings.lub as the game reads it.
#include "Contents/Configuration/GameSettingsMgr.h"
#include "Contents/Sound/SoundMgr.h"
#include "Render/Device/DisplayMode.h"
#include "Render/Device/RenderAdapter.h"
#include "Render/Device/RenderBackends.h"
#include "Render/DeviceContext/DCSurface.h"
#include "UI/GameSettings/GameSettingsUI.h"
#include "UI/GameSettings/TalkType.h"

#include <map>

#include <cstring>
#include <new>
#include <string>
#include <vector>

namespace {
  // A sound manager that only keeps its volumes.
  alignas(8) unsigned char g_soundStorage[sizeof(CSoundMgr)];

  constexpr GUID kDeviceGuid = {0x12345678, 0x1234, 0x1234, {1, 2, 3, 4, 5, 6, 7, 8}};
}

// GameSettingsUI.cpp's (Gravity's settings window, not in the preview): the options a hotkey switches.
std::map<TALKTYPE, int> g_optionHotkeys = {{TT_HIDE_PLAYER_ON_OFF, 59}, {TT_HIDE_SUMMON_ON_OFF, 63}};

int CSoundMgr::Volume() const {
  return this->streamVolume;
}

void CSoundMgr::SetVolume(int volume) {
  this->streamVolume = volume;
}

void CSoundMgr::SetTargetVolume(int volume) {
  this->targetVolume = volume;
}

void CSoundMgr::SetSampleVolume(int volume) {
  this->sampleVolume = volume;
}

void CSoundMgr::Set3DVolume(int) {
}

RenderSystemHolder::RenderSystemHolder() : system(nullptr) {
}

std::int32_t RenderSystemHolder::Backend() const {
  return RENDER_BACKEND_DX9;
}

void RenderSystemHolder::UpdateOption() {
}

std::vector<RenderBackend> EnumerateRenderBackends() {
  return {{RENDER_BACKEND_DX7, "DirectX 7"}, {RENDER_BACKEND_DX9, "DirectX 9"}};
}

std::vector<RenderAdapter> EnumerateRenderAdapters(int backend) {
  return {RenderAdapter(backend, 0, "NVIDIA GeForce RTX 3090", GUID{}, GUID{}, kDeviceGuid, "\\\\.\\DISPLAY1")};
}

RenderAdapter SelectedRenderAdapter() {
  return EnumerateRenderAdapters(RENDER_BACKEND_DX9).front();
}

bool RenderAdapter::Matches(const RenderAdapter& selected) const {
  return this->backend == selected.backend && std::memcmp(&this->deviceGuid, &selected.deviceGuid, sizeof(GUID)) == 0 &&
         this->deviceName == selected.deviceName;
}

std::vector<DisplayMode> EnumerateDisplayModes(int, unsigned) {
  static const unsigned kSizes[][2] = {{800, 600},   {1024, 768},  {1280, 720},  {1280, 1024}, {1366, 768},  {1600, 900},
                                       {1680, 1050}, {1920, 1080}, {2560, 1080}, {2560, 1440}, {3440, 1440}, {3840, 2160}};
  std::vector<DisplayMode> modes;
  for (const auto& size : kSizes) {
    DisplayMode mode;
    mode.width = size[0];
    mode.height = size[1];
    mode.bitsPerPixel = 32;
    mode.description = std::to_string(size[0]) + " x " + std::to_string(size[1]) + " x 32";
    modes.push_back(mode);
  }
  return modes;
}

bool DisplayMode::Matches(const DisplayMode& other) const {
  return this->width == other.width && this->height == other.height && this->bitsPerPixel == other.bitsPerPixel;
}

ScreenDimensions* DefaultResolution(ScreenDimensions* output) {
  output->width = 1920;
  output->height = 1080;
  return output;
}

namespace preview {
  // Before the window first opens: the game made these while it started.
  void PrepareSettingsWindow() {
    if (g_soundMgr == nullptr) {
      g_soundMgr = reinterpret_cast<CSoundMgr*>(g_soundStorage);
      g_soundMgr->streamVolume = 100;
      g_soundMgr->targetVolume = 100;
      g_soundMgr->sampleVolume = 80;
    }
    if (Singleton<CGameSettingsMgr>::s_instance == nullptr) {
      Singleton<CGameSettingsMgr>::s_instance = new (std::nothrow) CGameSettingsMgr;
      Singleton<CGameSettingsMgr>::s_instance->LoadSettings();
    }
  }
}
