// The overlay's options: overlay.conf, SteamVR's settings (a fake here), and the
// import of options that moved from the first to the second.
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <string>

#include "overlay_options.h"
#include "platform.h"

using namespace recline;

static int g_fail = 0;
#define CHECK(cond)                                                 \
  do {                                                              \
    if (!(cond)) {                                                  \
      ++g_fail;                                                     \
      fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    }                                                               \
  } while (0)

namespace {

// Numbers only, like the options.
class FakeSettings : public vr::IVRSettings {
 public:
  std::map<std::string, double> v;
  int writes = 0;
  bool refuse = false;

  const char* GetSettingsErrorNameFromEnum(vr::EVRSettingsError) override { return ""; }
  void SetBool(const char* s, const char* k, bool b, vr::EVRSettingsError* e) override { Set(s, k, b, e); }
  void SetInt32(const char* s, const char* k, int32_t i, vr::EVRSettingsError* e) override { Set(s, k, i, e); }
  void SetFloat(const char* s, const char* k, float f, vr::EVRSettingsError* e) override { Set(s, k, f, e); }
  void SetString(const char*, const char*, const char*, vr::EVRSettingsError*) override {}
  bool GetBool(const char* s, const char* k, vr::EVRSettingsError* e) override { return Get(s, k, e) != 0; }
  int32_t GetInt32(const char* s, const char* k, vr::EVRSettingsError* e) override { return int32_t(Get(s, k, e)); }
  float GetFloat(const char* s, const char* k, vr::EVRSettingsError* e) override { return float(Get(s, k, e)); }
  void GetString(const char*, const char*, char*, uint32_t, vr::EVRSettingsError*) override {}
  void RemoveSection(const char*, vr::EVRSettingsError*) override {}
  void RemoveKeyInSection(const char*, const char*, vr::EVRSettingsError*) override {}

 private:
  void Set(const char* s, const char* k, double x, vr::EVRSettingsError* e) {
    ++writes;
    *e = refuse ? vr::VRSettingsError_WriteFailed : vr::VRSettingsError_None;
    if (!refuse) v[std::string(s) + "/" + k] = x;
  }
  double Get(const char* s, const char* k, vr::EVRSettingsError* e) {
    const auto it = v.find(std::string(s) + "/" + k);
    *e = it == v.end() ? vr::VRSettingsError_UnsetSettingHasNoDefault : vr::VRSettingsError_None;
    return it == v.end() ? 0 : it->second;
  }
};

void WriteConf(const char* text) {
  std::filesystem::create_directories(OverlayOptionsPath().parent_path());
  std::ofstream(OverlayOptionsPath(), std::ios::trunc) << text;
}

std::string ReadConf() {
  std::ifstream f(OverlayOptionsPath());
  return {std::istreambuf_iterator<char>(f), {}};
}

constexpr const char* kOldConf =
    "levelOnly=1\nkeepPosition=0\neyeHeight=1.35\nseatedReset=0\nshowInDashboard=0\n"
    "systemRecenter=1\nsystemRecenterTilt=50\n";

}  // namespace

int main() {
  const auto dir = std::filesystem::temp_directory_path() / "recline_test_options";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);
  SetProcessEnv("XDG_CONFIG_HOME", dir.string().c_str());
  SetProcessEnv("LOCALAPPDATA", dir.string().c_str());
  // Never touch the user's own options.
  if (OverlayOptionsPath().string().find("recline_test_options") == std::string::npos) {
    fprintf(stderr, "FAIL: the config directory was not redirected\n");
    return 1;
  }

  {  // Nothing set anywhere: the defaults, and nothing to import.
    FakeSettings s;
    OverlayOptions o;
    LoadOverlayOptions(&o);
    LoadSteamVROptions(&s, &o);
    CHECK(o.showInDashboard && o.systemRecenter && o.systemRecenterTilt == 35);
    CHECK(!ImportOldOptions(&s));
    CHECK(s.writes == 0 && !std::filesystem::exists(OverlayOptionsPath()));
  }
  {  // SteamVR refuses: overlay.conf keeps everything for the next try.
    WriteConf(kOldConf);
    FakeSettings s;
    s.refuse = true;
    CHECK(!ImportOldOptions(&s));
    CHECK(ReadConf() == kOldConf);
  }
  {  // The import moves what changed, keeps the rest, and happens once.
    FakeSettings s;
    CHECK(ImportOldOptions(&s));
    CHECK(s.writes == 2);  // systemRecenter is at its default
    OverlayOptions o;
    LoadOverlayOptions(&o);
    LoadSteamVROptions(&s, &o);
    CHECK(o.rc.levelOnly && !o.rc.keepPosition && o.rc.eyeHeight == 1.35 && !o.seatedReset);
    CHECK(!o.showInDashboard && o.systemRecenter && o.systemRecenterTilt == 50);
    CHECK(ReadConf() == "levelOnly=1\nkeepPosition=0\neyeHeight=1.35\nseatedReset=0\n");
    s.v["driver_recline/showInDashboard"] = 1;  // the user, on the settings page
    CHECK(!ImportOldOptions(&s));
    LoadSteamVROptions(&s, &o);
    CHECK(o.showInDashboard);
  }
  {  // Saving writes only what changed; out-of-range tilts are clamped.
    FakeSettings s;
    OverlayOptions o;
    CHECK(SaveSteamVROptions(&s, o) && s.writes == 0);
    o.systemRecenter = false;
    CHECK(SaveSteamVROptions(&s, o) && s.writes == 1);
    s.v["driver_recline/systemRecenterTilt"] = 500;
    LoadSteamVROptions(&s, &o);
    CHECK(!o.systemRecenter && o.systemRecenterTilt == kMaxSystemRecenterTilt);
  }

  std::filesystem::remove_all(dir);
  if (g_fail) return 1;
  printf("ok\n");
  return 0;
}
