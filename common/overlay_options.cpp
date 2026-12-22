#include "overlay_options.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <fstream>

#include "platform.h"

namespace recline {

namespace fs = std::filesystem;

fs::path Utf8Path(const std::string& s) { return fs::path(std::u8string(s.begin(), s.end())); }

fs::path OverlayOptionsPath() { return Utf8Path(UserConfigDir()) / "recline-vr" / "overlay.conf"; }

namespace {

constexpr const char* kSection = "driver_recline";

// Calls f(key, value) for each "key=number" line of overlay.conf.
template <class F>
void ForEachOption(F f) {
  std::ifstream in(OverlayOptionsPath());
  std::string line;
  while (std::getline(in, line)) {
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    char* end;
    const double v = strtod(line.c_str() + eq + 1, &end);
    if (end != line.c_str() + eq + 1) f(line.substr(0, eq), v);
  }
}

double ClampTilt(double v) { return std::clamp(v, kMinSystemRecenterTilt, kMaxSystemRecenterTilt); }

}  // namespace

void LoadOverlayOptions(OverlayOptions* o) {
  ForEachOption([o](const std::string& k, double v) {
    if (k == "levelOnly") o->rc.levelOnly = v != 0;
    else if (k == "keepPosition") o->rc.keepPosition = v != 0;
    else if (k == "eyeHeight" && v >= 0.2 && v <= 2.5) o->rc.eyeHeight = v;
    else if (k == "seatedReset") o->seatedReset = v != 0;
  });
}

bool SaveOverlayOptions(const OverlayOptions& o) {
  const fs::path path = OverlayOptionsPath();
  std::error_code ec;
  fs::create_directories(path.parent_path(), ec);
  {
    std::ofstream f(path, std::ios::trunc);
    if (!f) return false;
    char buf[256];
    snprintf(buf, sizeof buf,
             "levelOnly=%d\nkeepPosition=%d\neyeHeight=%.2f\nseatedReset=%d\n",
             o.rc.levelOnly, o.rc.keepPosition, o.rc.eyeHeight, o.seatedReset);
    f << buf;
    if (!f) return false;
  }
  // Explicit mode (and repair of an older file): SteamVR may launch us with
  // umask 0, which would leave the file world-writable.
  fs::permissions(path, fs::perms::owner_read | fs::perms::owner_write | fs::perms::group_read |
                            fs::perms::others_read, ec);
  return true;
}

void LoadSteamVROptions(vr::IVRSettings* settings, OverlayOptions* o) {
  if (!settings) return;
  auto get = [&](const char* key, bool* v) {
    vr::EVRSettingsError e = vr::VRSettingsError_None;
    const bool b = settings->GetBool(kSection, key, &e);
    if (e == vr::VRSettingsError_None) *v = b;
  };
  get("showInDashboard", &o->showInDashboard);
  get("systemRecenter", &o->systemRecenter);
  vr::EVRSettingsError e = vr::VRSettingsError_None;
  const float tilt = settings->GetFloat(kSection, "systemRecenterTilt", &e);
  if (e == vr::VRSettingsError_None) o->systemRecenterTilt = ClampTilt(tilt);
}

bool SaveSteamVROptions(vr::IVRSettings* settings, const OverlayOptions& o) {
  if (!settings) return false;
  OverlayOptions cur;
  LoadSteamVROptions(settings, &cur);
  bool ok = true;
  auto set = [&](const char* key, bool from, bool to) {
    if (from == to) return;
    vr::EVRSettingsError e = vr::VRSettingsError_None;
    settings->SetBool(kSection, key, to, &e);
    ok = ok && e == vr::VRSettingsError_None;
  };
  set("showInDashboard", cur.showInDashboard, o.showInDashboard);
  set("systemRecenter", cur.systemRecenter, o.systemRecenter);
  if (cur.systemRecenterTilt != o.systemRecenterTilt) {
    vr::EVRSettingsError e = vr::VRSettingsError_None;
    settings->SetFloat(kSection, "systemRecenterTilt", float(o.systemRecenterTilt), &e);
    ok = ok && e == vr::VRSettingsError_None;
  }
  return ok;
}

bool ImportOldOptions(vr::IVRSettings* settings) {
  if (!settings) return false;
  OverlayOptions o;
  LoadSteamVROptions(settings, &o);
  bool found = false;
  ForEachOption([&](const std::string& k, double v) {
    if (k == "showInDashboard") o.showInDashboard = v != 0;
    else if (k == "systemRecenter") o.systemRecenter = v != 0;
    else if (k == "systemRecenterTilt") o.systemRecenterTilt = ClampTilt(v);
    else return;
    found = true;
  });
  // On a failure overlay.conf keeps them, for the next start to try again.
  if (!found || !SaveSteamVROptions(settings, o)) return false;
  LoadOverlayOptions(&o);
  return SaveOverlayOptions(o);
}

}  // namespace recline
