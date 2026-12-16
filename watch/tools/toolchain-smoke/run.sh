#!/usr/bin/env bash
# Clean toolchain smoke checks for PBW-116. Host-only evidence; no physical-device validation.
# Usage: IDF_PATH=<ESP-IDF v5.5.5 checkout> watch/tools/toolchain-smoke/run.sh [WORKDIR]
# Needs network (git clone, ESP component registry, npm) and an installed `./install.sh esp32s3`.
set -euo pipefail

# --- Pins (keep in sync with watch/docs/toolchain-handoff.md) ---
IDF_TAG="v5.5.5"; IDF_COMMIT="b774170ff46c393eeb5e495ea37936038d3f4f4f"
WAVESHARE_REPO="https://github.com/waveshareteam/ESP32-S3-Touch-AMOLED-2.06"
WAVESHARE_COMMIT="3de8684cc3b27a8b6aa920157ecf399287528181"
LVGL_PORT_REPO="https://github.com/lvgl/lv_port_pc_vscode.git"
LVGL_PORT_BRANCH="release/v9.5"; LVGL_PORT_COMMIT="618e9c78dbbf48f5a4e0e3039bd43644e18f037e"
LVGL_TAG="v9.5.0"; LVGL_COMMIT="85aa60d18b3d5e5588d7b247abf90198f07c8a63"
LV_FONT_CONV="1.5.3"
FONT_SHA256="8a4b2073d8d3c0593b1bf8e42b8fbd732fe0acfaf2c83e25531fc38fa6c25b0d"
# Host tool pins, enforced below. Homebrew cannot install old versions, so on a newer
# machine this fails (BLOCKED) until the pins and handoff are reviewed and bumped.
HOST_CMAKE="4.5.1"; HOST_NINJA="1.13.2"; HOST_PKGCONF="3.0.11"; HOST_SDL2="2.32.74"
HOST_PYTHON="3.13.7"; HOST_NODE="26.15.0"; HOST_CLANG="21.0.0"

HERE="$(cd "$(dirname "$0")" && pwd)"
WORK="${1:-$(mktemp -d)}"
: "${IDF_PATH:?set IDF_PATH to an ESP-IDF ${IDF_TAG} checkout}"
mkdir -p "$WORK"; WORK="$(cd "$WORK" && pwd)"
step() { printf '\n== %s\n' "$*"; }
fail() { echo "FAIL: $*" >&2; exit 1; }

step "Host tool pins"
want() { [ "$2" = "$3" ] || fail "$1 is $2, pinned $3"; echo "ok $1 $2"; }
want cmake   "$(cmake --version | sed -n '1s/.* //p')" "$HOST_CMAKE"
want ninja   "$(ninja --version)" "$HOST_NINJA"
want pkgconf "$(pkg-config --version)" "$HOST_PKGCONF"
want sdl2    "$(pkg-config --modversion sdl2)" "$HOST_SDL2"
want python3 "$(python3 -c 'import platform;print(platform.python_version())')" "$HOST_PYTHON"
want node    "$(node --version | sed 's/^v//')" "$HOST_NODE"
want clang   "$(clang --version | sed -n '1s/.*version \([0-9.]*\).*/\1/p')" "$HOST_CLANG"

step "ESP-IDF pin"
[ "$(git -C "$IDF_PATH" rev-parse HEAD)" = "$IDF_COMMIT" ] || fail "IDF_PATH is not $IDF_TAG ($IDF_COMMIT)"
# shellcheck disable=SC1091
. "$IDF_PATH/export.sh" >/dev/null
idf.py --version | grep -q "$IDF_TAG" || fail "idf.py is not $IDF_TAG"

step "Vendor sources (pinned)"
git clone -q --filter=blob:none "$WAVESHARE_REPO" "$WORK/waveshare"
git -C "$WORK/waveshare" checkout -q "$WAVESHARE_COMMIT"

step "1/4 Vendor LVGL demo for ESP32-S3 (lock must match recorded pin)"
cp -R "$WORK/waveshare/examples/esp-idf/02_lvgl_demo_v9" "$WORK/lvgl_demo"
cp "$HERE/vendor-lvgl-demo.dependencies.lock" "$WORK/lvgl_demo/dependencies.lock"
( cd "$WORK/lvgl_demo" && idf.py set-target esp32s3 >/dev/null && idf.py build >"$WORK/lvgl_demo.log" 2>&1 ) || { tail -30 "$WORK/lvgl_demo.log"; fail "vendor LVGL demo build"; }
diff -q "$HERE/vendor-lvgl-demo.dependencies.lock" "$WORK/lvgl_demo/dependencies.lock" >/dev/null || fail "dependencies.lock drifted from the pin"
echo "PASS vendor LVGL demo"

step "2/4 Isolated HID example for ESP32-S3 (ESP-IDF esp_hid_device)"
cp -R "$IDF_PATH/examples/bluetooth/esp_hid_device" "$WORK/hid_example"
( cd "$WORK/hid_example" && idf.py set-target esp32s3 >/dev/null && idf.py build >"$WORK/hid_example.log" 2>&1 ) || { tail -30 "$WORK/hid_example.log"; fail "HID example build"; }
echo "PASS HID example"

step "3/4 SDL2 host build (lv_port_pc_vscode, LVGL $LVGL_TAG)"
git clone -q --branch "$LVGL_PORT_BRANCH" "$LVGL_PORT_REPO" "$WORK/host"
git -C "$WORK/host" checkout -q "$LVGL_PORT_COMMIT"
git -C "$WORK/host" submodule update -q --init --recursive
git -C "$WORK/host/lvgl" checkout -q "$LVGL_TAG"
[ "$(git -C "$WORK/host/lvgl" rev-parse HEAD)" = "$LVGL_COMMIT" ] || fail "LVGL $LVGL_TAG is not $LVGL_COMMIT"
pkg-config --modversion sdl2
( cd "$WORK/host" && cmake -S . -B build -G Ninja >"$WORK/host.log" 2>&1 && cmake --build build --parallel >>"$WORK/host.log" 2>&1 ) || { tail -30 "$WORK/host.log"; fail "SDL2 host build"; }
[ -x "$WORK/host/bin/main" ] || fail "host binary missing"
echo "PASS SDL2 host build"

step "4/4 Shared font pipeline: reproducible generation, compiles for host and ESP32-S3"
TTF="$WORK/host/lvgl/scripts/built_in_font/Montserrat-Medium.ttf"
for d in a b; do
  mkdir -p "$WORK/font/$d"; cp "$TTF" "$WORK/font/$d/m.ttf"
  ( cd "$WORK/font/$d" && npx --yes "lv_font_conv@$LV_FONT_CONV" --font m.ttf --size 28 --bpp 4 --format lvgl \
      --lv-include lvgl.h --range 0x20-0x7E,0xA0-0xFF,0x100-0x17F --no-compress -o pb_font.c )
done
A="$(shasum -a 256 "$WORK/font/a/pb_font.c" | cut -d' ' -f1)"; B="$(shasum -a 256 "$WORK/font/b/pb_font.c" | cut -d' ' -f1)"
[ "$A" = "$B" ] || fail "font generation is not reproducible"
[ "$A" = "$FONT_SHA256" ] || fail "font output $A differs from recorded $FONT_SHA256 (generator or inputs drifted)"
echo "font sha256 $A"
INC=(-DLV_CONF_INCLUDE_SIMPLE -I"$WORK/host" -I"$WORK/host/lvgl")
cc "${INC[@]}" -c "$WORK/font/a/pb_font.c" -o "$WORK/font/host.o"
xtensa-esp32s3-elf-gcc -mlongcalls "${INC[@]}" -c "$WORK/font/a/pb_font.c" -o "$WORK/font/xtensa.o"
echo "PASS font pipeline"

printf '\nALL PASS (host-only; physical validation NOT RUN). Work dir: %s\n' "$WORK"
