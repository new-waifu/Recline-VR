#!/bin/sh
# Installs Recline VR for the current user from the directory this script is in:
# a build's stage (one platform) or a release package (several platforms).
# Copies the files for this machine to $DEST, which becomes the driver's root,
# and registers the driver and the overlay with SteamVR.
# Only touches $DEST and SteamVR's per-user registries; nothing in /opt.
set -eu
SRC=$(cd "$(dirname "$0")" && pwd)
DEST=${DEST:-$HOME/.local/share/recline-vr}
case $(uname -m) in
  x86_64) PLATFORM=linux64 ;;
  aarch64 | arm64) PLATFORM=linuxarm64 ;;
  *) echo "Recline VR has no build for $(uname -m)" >&2; exit 1 ;;
esac
# SteamVR's vrpathreg: the Frame's fixed location, else a PC Steam install.
if [ -z "${VRPATHREG:-}" ]; then
  VRPATHREG=/opt/steamvr/bin/linuxarm64/vrpathreg
  [ -x "$VRPATHREG" ] || VRPATHREG=$HOME/.steam/steam/steamapps/common/SteamVR/bin/vrpathreg.sh
fi

if [ ! -f "$SRC/bin/$PLATFORM/driver_recline.so" ]; then
  echo "$SRC has no $PLATFORM build (bin/$PLATFORM/driver_recline.so)" >&2
  exit 1
fi

# Replace each file by rename, never in place: on an update the driver and shim
# are mapped by SteamVR and the overlay binary is running.
put() { # relative path
  mkdir -p "$(dirname "$DEST/$1")"
  cp -p "$SRC/$1" "$DEST/$1.new.$$"
  mv -f "$DEST/$1.new.$$" "$DEST/$1"
}

if [ "$SRC" != "$DEST" ]; then
  # Other platforms' bin/ directories stay behind.
  (cd "$SRC" && find "bin/$PLATFORM" resources -type f) | while read -r f; do put "$f"; done
  for f in driver.vrdrivermanifest recline_overlay.vrmanifest VERSION install.sh uninstall.sh \
           LICENSE THIRD_PARTY.md; do
    put "$f"
  done
fi
# Archives and CI artifacts do not always keep the execute bits.
chmod +x "$DEST/bin/$PLATFORM/recline_overlay" "$DEST/bin/$PLATFORM/reclinectl" \
         "$DEST/install.sh" "$DEST/uninstall.sh"

# Up to v1.2 the driver's root was $DEST/recline, with the overlay, reclinectl
# and the overlay's resources directly in $DEST. The overlay manifest kept its
# path, so registering it again below updates it.
if [ -f "$DEST/recline/driver.vrdrivermanifest" ]; then
  "$VRPATHREG" removedriver "$DEST/recline" || true
  rm -rf "$DEST/recline"
  rm -f "$DEST/recline_overlay" "$DEST/reclinectl" "$DEST/actions.json" \
        "$DEST/bindings_frame_controller.json" "$DEST/bindings_knuckles.json" "$DEST/icon.png"
  echo "removed the previous install layout"
fi

# After registering a driver, `vrpathreg adddriver` runs
#   xdg-open 'vrmonitor://driverinstalled'
# to tell SteamVR's vrmonitor window. It does this whenever the path is newly
# added, unless SteamVR isn't running (it checks by connecting as a
# background app). It has no flag or environment variable to turn this off.
# Running vrmonitor once creates valve-vrmonitor.desktop, which handles
# vrmonitor: links. The Steam Frame never runs vrmonitor, so nothing handles
# the link there, and KDE pops up
# "Error - KIO Client: Could not read file: vrmonitor://driverinstalled"
# whenever an install newly registers the driver. The pop-up is harmless (the
# driver is already registered and vrpathreg still exits 0) but alarming. So
# when no desktop file claims x-scheme-handler/vrmonitor, give this one
# vrpathreg call a no-op xdg-open at the front of PATH. vrpathreg runs
# xdg-open through the shell by name, with PATH passed through. On a PC that
# has run vrmonitor, the handler exists and vrmonitor gets the link as SteamVR
# intends. Only adddriver opens the link, so removedriver (above, and in
# uninstall.sh) needs no shim.
vrmonitor_url_handled() {
  for dir in "${XDG_DATA_HOME:-$HOME/.local/share}" \
             $(printf '%s' "${XDG_DATA_DIRS:-/usr/local/share:/usr/share}" | tr ':' ' '); do
    grep -rqs 'x-scheme-handler/vrmonitor' "$dir/applications" && return 0
  done
  return 1
}
if vrmonitor_url_handled; then
  "$VRPATHREG" adddriver "$DEST"
else
  shim=$(mktemp -d)
  trap 'rm -rf "$shim"' EXIT
  printf '#!/bin/sh\nexit 0\n' >"$shim/xdg-open"
  chmod +x "$shim/xdg-open"
  PATH="$shim:$PATH" "$VRPATHREG" adddriver "$DEST"
  rm -rf "$shim"
  trap - EXIT
fi
echo "driver registered: $DEST"

if pgrep -x vrserver >/dev/null 2>&1; then
  "$DEST/bin/$PLATFORM/reclinectl" register
else
  echo "SteamVR is not running: start it and run '$DEST/bin/$PLATFORM/reclinectl register'"
fi

echo "Restart SteamVR to load this version of Recline VR (on the Frame: steamvr restart)."
