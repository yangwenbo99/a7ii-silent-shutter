#!/bin/bash
# Attended Wi-Fi ADB installer / uninstaller for Silent Shutter (ILCE-7M2 4.01).
# Supports --dry-run (offline verification only, zero network/camera access),
# --install (attended one-shot install with pre/post SHA-256 verification), and
# --uninstall (clean removal of org.gianthard.a7iisilentshutter).
set -euo pipefail
umask 077
cd "$(dirname "$0")/.."

APK=""
PKG="org.gianthard.a7iisilentshutter"
CAM_HOST="${A7II_HOST:-10.42.0.143}"
EXPECTED_BUILD_PROP_SHA256="bb3f9c42fddd39502b31ff9a7e3fdc2cce9ca6c8e5c2e63b17aec49f360f4631"

usage() {
    cat <<'EOF'
Usage:
  bash scripts/install_app.sh [--apk PATH] --dry-run
  bash scripts/install_app.sh [--apk PATH] --install
  bash scripts/install_app.sh --uninstall

Environment:
  A7II_HOST   Camera Wi-Fi IP shown in OpenMemories:Tweak (default: 10.42.0.143)
EOF
}

mode=""
while [[ $# -gt 0 ]]; do
    case "$1" in
        --apk)
            [[ $# -ge 2 ]] || { usage >&2; exit 2; }
            APK="$2"
            shift 2
            ;;
        --dry-run|--install|--uninstall)
            [[ -z "$mode" ]] || { usage >&2; exit 2; }
            mode="$1"
            shift
            ;;
        *)
            usage >&2
            exit 2
            ;;
    esac
done
[[ -n "$mode" ]] || { usage >&2; exit 2; }

if [[ -z "$APK" ]]; then
    if [[ -f "build/SilentShutter.apk" ]]; then
        APK="build/SilentShutter.apk"
    elif [[ -f "SilentShutter.apk" ]]; then
        APK="SilentShutter.apk"
    else
        APK="build/SilentShutter.apk"
    fi
fi

CAM_TARGET="${CAM_HOST}:5555"

if [[ "$mode" != "--uninstall" ]]; then
    if [[ ! -f "$APK" ]]; then
        echo "ERROR: $APK not found. Download SilentShutter.apk from Releases (pass --apk) or run ./build.sh." >&2
        exit 1
    fi
    python3 -ISB - "$APK" <<'PY'
import hashlib, pathlib, sys, zipfile
apk_path = pathlib.Path(sys.argv[1])
data = apk_path.read_bytes()
with zipfile.ZipFile(apk_path) as zf:
    names = set(zf.namelist())
    required = {
        "AndroidManifest.xml",
        "classes.dex",
        "resources.arsc",
        "res/drawable-nodpi-v4/ic_launcher.png",
        "lib/armeabi-v7a/libsilentjni.so",
        "lib/armeabi-v7a/libsilentctl.so",
    }
    if "res/drawable-nodpi/ic_launcher.png" in names:
        required.remove("res/drawable-nodpi-v4/ic_launcher.png")
        required.add("res/drawable-nodpi/ic_launcher.png")
    missing = required - names
    if missing:
        raise SystemExit(f"APK missing required members: {sorted(missing)}")
    ctl_sha = hashlib.sha256(zf.read("lib/armeabi-v7a/libsilentctl.so")).hexdigest()
    jni_sha = hashlib.sha256(zf.read("lib/armeabi-v7a/libsilentjni.so")).hexdigest()
print(f"Verified local APK: {apk_path} ({len(data)} bytes)")
print(f"  APK SHA-256         : {hashlib.sha256(data).hexdigest()}")
print(f"  libsilentctl.so     : {ctl_sha}")
print(f"  libsilentjni.so     : {jni_sha}")
PY
fi

if [[ "$mode" == "--dry-run" ]]; then
    echo "DRY-RUN PASS: zero network or ADB commands executed."
    echo "When ready on your camera-connected computer (OpenMemories:Tweak Wi-Fi ADB ON at ${CAM_TARGET}):"
    echo "  A7II_HOST=${CAM_HOST} bash scripts/install_app.sh --install"
    exit 0
fi

command -v adb >/dev/null 2>&1 || { echo "ERROR: adb not found in PATH." >&2; exit 1; }
work=$(mktemp -d "${TMPDIR:-/tmp}/silentshutter-adb.XXXXXXXX")
cleanup() {
    adb disconnect "$CAM_TARGET" >/dev/null 2>&1 || true
    rm -rf "$work"
}
trap cleanup EXIT

echo "Connecting to camera Wi-Fi ADB at ${CAM_TARGET}..."
timeout 15 adb connect "$CAM_TARGET"
timeout 15 adb -s "$CAM_TARGET" pull /system/build.prop "$work/build.prop.raw" >/dev/null
got_sha=$(sha256sum "$work/build.prop.raw" | awk '{print $1}')
if [[ "$got_sha" != "$EXPECTED_BUILD_PROP_SHA256" ]]; then
    echo "ABORT: Camera /system/build.prop SHA-256 ($got_sha) is NOT Sony ILCE-7M2 firmware 4.01!" >&2
    exit 13
fi
echo "Confirmed camera identity: Sony ILCE-7M2 firmware 4.01"

if [[ "$mode" == "--uninstall" ]]; then
    un_out=$(timeout 45 adb -s "$CAM_TARGET" uninstall "$PKG" | tr -d '\r')
    echo "$un_out"
    if ! grep -Fxq "Success" <<< "$un_out"; then
        echo "ERROR: PackageManager did not confirm uninstall Success." >&2
        exit 1
    fi
    echo "Uninstalled $PKG cleanly. Power-cycle camera to clear any active volatile RAM patch."
    exit 0
fi

echo "Checking /data free space..."
df_out=$(timeout 15 adb -s "$CAM_TARGET" shell "/system/bin/df /data" | tr -d '\r')
echo "$df_out"
python3 -ISB - "$df_out" <<'PY'
import re, sys
toks = sys.argv[1].split()
if len(toks) != 10 or toks[:6] != ["Filesystem", "Size", "Used", "Free", "Blksize", "/data"]:
    raise SystemExit(f"Unexpected /data df format: {toks}")
m = re.fullmatch(r"([0-9]{1,4})([KMG])", toks[8])
if not m:
    raise SystemExit(f"Unexpected /data Free token: {toks[8]}")
free_kb = int(m.group(1)) * {"K": 1, "M": 1024, "G": 1048576}[m.group(2)]
if free_kb < 2048:
    raise SystemExit(f"Insufficient /data free space ({free_kb} KB < 2048 KB)")
PY
local_sha=$(sha256sum "$APK" | awk '{print $1}')

install_flags=(-r)
if adb --help 2>&1 | grep -q -- '--no-streaming'; then
    install_flags+=(--no-streaming)
fi
echo "Installing $APK ($PKG)..."
inst_out=$(timeout 90 adb -s "$CAM_TARGET" install "${install_flags[@]}" "$APK" | tr -d '\r')
echo "$inst_out"
if ! grep -Fxq "Success" <<< "$inst_out"; then
    echo "ERROR: PackageManager did not confirm install Success." >&2
    exit 1
fi

remote_line=$(timeout 15 adb -s "$CAM_TARGET" shell "pm path $PKG" | tr -d '\r')
remote_path="${remote_line#package:}"
if [[ -z "$remote_path" || "$remote_path" == "$remote_line" ]]; then
    echo "ERROR: Could not query installed package path ($remote_line)" >&2
    exit 1
fi
timeout 30 adb -s "$CAM_TARGET" pull "$remote_path" "$work/installed.apk" >/dev/null
installed_sha=$(sha256sum "$work/installed.apk" | awk '{print $1}')
if [[ "$installed_sha" != "$local_sha" ]]; then
    echo "ERROR: Pulled APK SHA-256 ($installed_sha) != local APK ($local_sha)!" >&2
    exit 1
fi

echo "SUCCESS: Silent Shutter installed and verified on ILCE-7M2 4.01 ($remote_path)."
echo "Open MENU -> Application -> Application List -> Silent Shutter on the camera."
