#!/usr/bin/env bash
# Standalone ESPHome validation & ESP32-C6 ESP-IDF compile-check script.
#
# Stages Tools/esp32/esphome/n32-swd-bridge.yaml and components/ into an
# isolated build cache directory with a synthetic common/base.yaml + dummy
# secrets.yaml so the firmware can be validated and compiled locally without
# modifying repository files or needing Home Assistant credentials.
#
# Usage:
#   bash Tools/esp32/check_esphome_build.sh             # incremental compile
#   bash Tools/esp32/check_esphome_build.sh --clean     # fresh full compile
#   bash Tools/esp32/check_esphome_build.sh --config-only

set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
ESPHOME_SRC="$SCRIPT_DIR/esphome"
CACHE_DIR="$REPO_ROOT/.esphome-check"
CLEAN=0
CONFIG_ONLY=0

while [[ $# -gt 0 ]]; do
  case "$1" in
    --clean)
      CLEAN=1
      shift
      ;;
    --config-only)
      CONFIG_ONLY=1
      shift
      ;;
    --cache-dir)
      CACHE_DIR="$2"
      shift 2
      ;;
    -h|--help)
      echo "Usage: $0 [--clean] [--config-only] [--cache-dir DIR]"
      exit 0
      ;;
    *)
      echo "ERROR: Unknown argument: $1" >&2
      exit 2
      ;;
  esac
done

# Locate esphome binary: explicit override -> active venv -> Tools/esp32/.venv -> PATH
ESPHOME_CMD=""
if [[ -n "${ESPHOME_BIN:-}" && -x "${ESPHOME_BIN}" ]]; then
  ESPHOME_CMD="$ESPHOME_BIN"
elif [[ -n "${VIRTUAL_ENV:-}" && -x "${VIRTUAL_ENV}/bin/esphome" ]]; then
  ESPHOME_CMD="${VIRTUAL_ENV}/bin/esphome"
elif [[ -x "$SCRIPT_DIR/.venv/bin/esphome" ]]; then
  ESPHOME_CMD="$SCRIPT_DIR/.venv/bin/esphome"
elif command -v esphome >/dev/null 2>&1; then
  ESPHOME_CMD="$(command -v esphome)"
else
  echo "ERROR: 'esphome' CLI not found." >&2
  echo "Install it into Tools/esp32/.venv with:" >&2
  echo "  python3 -m venv Tools/esp32/.venv" >&2
  echo "  Tools/esp32/.venv/bin/pip install esphome" >&2
  exit 1
fi

echo "[esphome-check] Using: $ESPHOME_CMD ($("$ESPHOME_CMD" version))"
echo "[esphome-check] Staging dir: $CACHE_DIR"

if [[ "$CLEAN" -eq 1 ]]; then
  echo "[esphome-check] Cleaning staging dir..."
  rm -rf "$CACHE_DIR"
fi

mkdir -p "$CACHE_DIR/components" "$CACHE_DIR/common"

# Copy only when changed so ESP-IDF incremental builds stay fast
sync_file() {
  local src="$1"
  local dst="$2"
  if [[ ! -f "$dst" ]] || ! cmp -s "$src" "$dst"; then
    cp "$src" "$dst"
  fi
}

sync_file "$ESPHOME_SRC/n32-swd-bridge.yaml" "$CACHE_DIR/n32-swd-bridge.yaml"
for hdr in "$ESPHOME_SRC/components/"*.h; do
  sync_file "$hdr" "$CACHE_DIR/components/$(basename "$hdr")"
done

# Write synthetic secrets.yaml (non-zero dummy test values, never real credentials)
SECRETS_TMP="$(mktemp)"
cat > "$SECRETS_TMP" <<'EOF'
wifi_ssid: "TestSSID"
wifi_password: "TestPassword123"
ap_password: "FallbackPassword123"
api_key: "AQIDBAUGBwgJCgsMDQ4PEBESExQVFhcYGRobHB0eHyA="
ota_password: "TestOtaPassword123"
EOF
sync_file "$SECRETS_TMP" "$CACHE_DIR/secrets.yaml"
rm -f "$SECRETS_TMP"

# Write minimal synthetic common/base.yaml matching HA ESPHome package expectations
BASE_TMP="$(mktemp)"
cat > "$BASE_TMP" <<'EOF'
logger:

api:
  encryption:
    key: !secret api_key

ota:
  - platform: esphome
    password: !secret ota_password

wifi:
  ssid: !secret wifi_ssid
  password: !secret wifi_password
  ap:
    ssid: "${devicename} Fallback"
    password: !secret ap_password

captive_portal:
EOF
sync_file "$BASE_TMP" "$CACHE_DIR/common/base.yaml"
rm -f "$BASE_TMP"

echo "[esphome-check] Validating YAML configuration..."
if ! "$ESPHOME_CMD" config "$CACHE_DIR/n32-swd-bridge.yaml" >"$CACHE_DIR/config.log" 2>&1; then
  cat "$CACHE_DIR/config.log" >&2
  echo "[esphome-check] FAIL: esphome config failed." >&2
  exit 1
fi
echo "[esphome-check] YAML config OK."

if [[ "$CONFIG_ONLY" -eq 1 ]]; then
  exit 0
fi

echo "[esphome-check] Compiling ESP32-C6 (ESP-IDF) firmware..."
BUILD_LOG="$CACHE_DIR/build.log"
set +e
"$ESPHOME_CMD" compile "$CACHE_DIR/n32-swd-bridge.yaml" 2>&1 | tee "$BUILD_LOG"
RC=${PIPESTATUS[0]}
set -e

if [[ "$RC" -ne 0 ]]; then
  echo "[esphome-check] FAIL: esphome compile exited with code $RC" >&2
  exit "$RC"
fi

echo ""
echo "=== ESP32-C6 Firmware Usage Summary ==="
grep -E "^(RAM:|Flash:|Total sizes:|Used static|Total image size)" "$BUILD_LOG" || true
echo "[esphome-check] PASS: ESPHome compile succeeded."
