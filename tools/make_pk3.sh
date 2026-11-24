#!/usr/bin/env bash
# Usage: tools/make_pk3.sh <modules_dir>
# Builds build/nitmod_custom.1.0.1.pk3 from pak/ and the client modules found in <modules_dir>.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODS="${1:?usage: tools/make_pk3.sh <modules_dir>}"
OUT="$ROOT/build/nitmod_custom.1.0.1.pk3"

MODULES=(
  cgame.mp.x86_64.so ui.mp.x86_64.so
  cgame.mp.i386.so ui.mp.i386.so
  cgame_mp_x86.dll ui_mp_x86.dll
  cgame_mac ui_mac
)

STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
cp -r "$ROOT/pak/." "$STAGE/"
for m in "${MODULES[@]}"; do
  if [ -f "$MODS/$m" ]; then cp "$MODS/$m" "$STAGE/"; else echo "missing module: $m" >&2; fi
done

mkdir -p "$ROOT/build"
rm -f "$OUT"
( cd "$STAGE" && zip -qr "$OUT" . )
echo "Created $OUT"
