// Persistent options of the overlay, shared with reclinectl. Each has one home:
//   - SteamVR's settings (section driver_recline), for the options on the Recline
//     page of SteamVR's settings: resources/settings/settingsschema.vrsettings
//     defines that page, default.vrsettings the defaults;
//   - overlay.conf in the user config directory, for those only the panel has.
// The transform itself is never persisted.
#pragma once

#include <openvr.h>

#include <filesystem>
#include <string>

#include "recenter_math.h"

namespace recline {

struct OverlayOptions {
  // overlay.conf
  RecenterOptions rc;
  bool seatedReset = true;

  // SteamVR's settings; the defaults match default.vrsettings, and apply while
  // the driver (whose file that is) is not loaded.
  // Keep the panel's icon in the SteamVR dashboard. When off, the overlay runs
  // without a dashboard entry (the input actions still work) and the panel is
  // only created while summoned.
  bool showInDashboard = true;
  // React to SteamVR's own recenter: recline when the view is tilted more than
  // systemRecenterTilt (degrees, pitch and roll combined) from upright,
  // otherwise undo any recline and keep SteamVR's behaviour. On by default:
  // it is how users recline without a dedicated shortcut (only the panel has a
  // default binding; see tools/gen_bindings.py).
  bool systemRecenter = true;
  double systemRecenterTilt = 35;
};

constexpr double kMinSystemRecenterTilt = 20, kMaxSystemRecenterTilt = 75;

// std::filesystem path from a UTF-8 string (the platform layer's encoding).
std::filesystem::path Utf8Path(const std::string& s);

std::filesystem::path OverlayOptionsPath();

// The overlay.conf options. Missing file or keys leave the defaults.
void LoadOverlayOptions(OverlayOptions* o);
bool SaveOverlayOptions(const OverlayOptions& o);

// The options in SteamVR's settings. Unset ones leave the defaults. Saving writes
// only values that differ from the current ones; false if SteamVR refused any.
void LoadSteamVROptions(vr::IVRSettings* settings, OverlayOptions* o);
bool SaveSteamVROptions(vr::IVRSettings* settings, const OverlayOptions& o);

// Up to v1.4 overlay.conf held all options. Moves those that now live in SteamVR's
// settings there, once: they are gone from overlay.conf afterwards. Returns
// whether anything was moved.
bool ImportOldOptions(vr::IVRSettings* settings);

}  // namespace recline
