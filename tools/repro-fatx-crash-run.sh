#!/usr/bin/env bash
#
# repro-fatx-crash-run.sh -- Minimum reproduction runner for FATX ERROR_DISK_FULL bug
#
# Loops xemu against a persistent HDD image across crashes/restarts until the bug is observed.
#
set -euo pipefail

: "${NXKRNL_XEMU:?path to xemu binary}"
: "${NXKRNL_HDD:?Xbox HDD qcow2 image}"

REPO="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPRO_DIR="$REPO/tests/xbe/fatx-repro"
NXDK_DIR="${NXDK_DIR:-$REPO/third_party/nxdk}"
BUILD_DIR="${NXKRNL_BUILD_DIR:-$REPO/build}"

echo "[1/3] Building kernel..."
cmake --build "$BUILD_DIR" --target flash.bin

echo "[2/3] Building fatx-repro XBE..."
(
    eval "$("$NXDK_DIR/bin/activate" -s)"
    make -C "$REPRO_DIR"
)

ISO="$REPRO_DIR/fatx-repro.iso"
[ -f "$ISO" ] || { echo "Missing $ISO" >&2; exit 125; }

WORKDIR="$(mktemp -d -t fatx-repro.XXXXXX)"
trap 'rm -rf "$WORKDIR"' EXIT

TMP_HDD="$WORKDIR/hdd.qcow2"
cp "$NXKRNL_HDD" "$TMP_HDD"

CONFIG="$WORKDIR/xemu.toml"
cat > "$CONFIG" <<EOF
[general]
show_welcome = false
skip_boot_anim = true

[sys]
mem_limit = '128'

[sys.files]
bootrom_path = ''
flashrom_path = '$BUILD_DIR/flash.bin'
eeprom_path = ''
hdd_path = '$TMP_HDD'
dvd_path = '$ISO'
EOF

MAX_ITERATIONS=5
echo "[3/3] Starting reproduction loop (up to $MAX_ITERATIONS iterations)..."

for i in $(seq 1 $MAX_ITERATIONS); do
    echo "--- Iteration $i / $MAX_ITERATIONS ---"
    LOG="$WORKDIR/iteration_$i.log"
    XEMU_LOG="$WORKDIR/iteration_${i}_xemu.log"

    set +e
    timeout -k 2 15 "$NXKRNL_XEMU" -config_path "$CONFIG" -device lpc47m157 -serial file:"$LOG" > "$XEMU_LOG" 2>&1
    rc=$?
    set -e

    if [ -f "$LOG" ]; then
        cat "$LOG"
    fi

    if grep -q "== fatx-repro end FAIL ==" "$LOG" 2>/dev/null; then
        echo ""
        echo "========================================================"
        echo "  BUG REPRODUCED on iteration $i!"
        echo "========================================================"
        exit 1
    fi

    echo "Iteration $i exited with code $rc (crash/abort expected in setup phase)"
done

echo "All $MAX_ITERATIONS iterations completed without reproducing failure."
exit 0
