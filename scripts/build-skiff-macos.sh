#!/usr/bin/env bash
# Build the existing Virtual FM-1 AU with experimental SKIFF support.
# Run from a checkout. Installation is opt-in and backs up the old AU.
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT="$PWD"
[[ "$(uname -s)" == Darwin ]] || { echo "macOS only"; exit 1; }
MODE="${1:---build-only}"
[[ "$MODE" == --build-only || "$MODE" == --install ]] || { echo "Usage: bash scripts/build-skiff-macos.sh [--install|--build-only]"; exit 2; }
for tool in git cmake python3 xcrun; do
  command -v "$tool" >/dev/null || { echo "Missing $tool. Install Xcode Command Line Tools and CMake/Python (e.g. Homebrew)."; exit 1; }
done
xcrun --find clang >/dev/null
git submodule update --init --recursive
WORK="$ROOT/build-skiff-local"
mkdir -p "$WORK"
exec > >(tee "$WORK/build.log") 2>&1
PIN=8df2d05dd7ded400a22a272ad514db3619814a8b
SOURCE="$WORK/skiff-$PIN"
if [[ ! -d "$SOURCE/.git" ]]; then
  git clone https://github.com/JREntwicklungen/skiff.git "$SOURCE"
fi
# Recreate only our dedicated host source tree's tracked files, not user files.
git -C "$SOURCE" fetch origin "$PIN"
git -C "$SOURCE" checkout --detach --force "$PIN"
python3 -m venv "$WORK/venv"
PY="$WORK/venv/bin/python"
"$PY" -m pip install pillow fonttools numpy scipy
(cd "$SOURCE"; "$PY" -c 'from tools.build import generate; generate()')
"$PY" engines/skiff/prepare_host_samples.py "$SOURCE"
"$PY" engines/skiff/prepare_host_stems.py "$SOURCE"
ARCH="$(uname -m)"
cmake -S "$ROOT" -B "$WORK/build" -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_C_COMPILER="$(xcrun --find clang)" -DCMAKE_CXX_COMPILER="$(xcrun --find clang++)" \
  -DCMAKE_OSX_ARCHITECTURES="$ARCH" -DCMAKE_OSX_SYSROOT="$(xcrun --sdk macosx --show-sdk-path)" \
  -DPython3_EXECUTABLE="$PY" -DFM1_BUILD_FELUCCA=ON -DFM1_BUILD_SKIFF=ON \
  -DFM1_SKIFF_SOURCE="$SOURCE" -DFM1_BUILD_AU=ON -DFM1_COPY_PLUGIN=OFF -DFM1_BUILD_TOOLS=ON
cmake --build "$WORK/build" --config Release --target VirtualFM1_AU fm1_probe --parallel 3
AU="$(find "$WORK/build" -type d -name 'Virtual FM-1.component' -print -quit)"
[[ -n "$AU" && -d "$AU" ]] || { echo "AU not found"; exit 1; }
codesign --force --deep --sign - "$AU"
echo "Built AU: $AU"
if [[ "$MODE" == --install ]]; then
  DEST="$HOME/Library/Audio/Plug-Ins/Components"
  mkdir -p "$DEST"
  if [[ -e "$DEST/Virtual FM-1.component" ]]; then
    BACKUP="$WORK/backup-$(date +%Y%m%d-%H%M%S)"
    mkdir "$BACKUP"
    ditto "$DEST/Virtual FM-1.component" "$BACKUP/Virtual FM-1.component"
    echo "Previous AU backed up: $BACKUP"
  fi
  STAGE="$(mktemp -d "$DEST/.skiff-install.XXXXXX")"
  ditto "$AU" "$STAGE/Virtual FM-1.component"
  if [[ -e "$DEST/Virtual FM-1.component" ]]; then
    mv "$DEST/Virtual FM-1.component" "$STAGE/previous.component"
  fi
  if ! mv "$STAGE/Virtual FM-1.component" "$DEST/Virtual FM-1.component"; then
    if [[ -e "$STAGE/previous.component" ]]; then mv "$STAGE/previous.component" "$DEST/Virtual FM-1.component"; fi
    exit 1
  fi
  rm -rf "$STAGE"
  echo "Installed. Close/reopen Logic if needed. AU validation:"
  expected="$(plutil -extract CFBundleShortVersionString raw "$AU/Contents/Info.plist")"
  # The AU registrar can briefly return the previous version after replacement.
  for attempt in 1 2 3 4 5; do
    if FM1_NO_DEVICE=1 auval -v aumu Fm1c Jscn > "$WORK/auval.log" 2>&1 &&
       grep -Fq "Component Version: $expected (" "$WORK/auval.log" &&
       grep -Fq "AU VALIDATION SUCCEEDED" "$WORK/auval.log"; then
      break
    fi
    if [[ "$attempt" == 5 ]]; then
      cat "$WORK/auval.log"
      echo "Could not validate installed AU $expected" >&2
      exit 1
    fi
    sleep 3
  done
  cat "$WORK/auval.log"
  echo "AU output bus diagnostics:"
  sed -n '/Output Scope Bus Configuration:/,/Bus 0, Has Channel Layouts/p' "$WORK/auval.log" | head -40
  echo "AU validation log: $WORK/auval.log"
fi
echo "Build log: $WORK/build.log"
