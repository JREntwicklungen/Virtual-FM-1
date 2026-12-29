#!/usr/bin/env bash
# Read-only SKIFF 2.8 hardware check. Build fm1_probe and the AU first.
set -euo pipefail
cd "$(dirname "$0")/../build-skiff-local/build"
[[ $# == 2 ]] || { echo "Provide FM-1 MIDI input and output IDs"; exit 2; }
cat > follow.mk <<'MAKE'
include CMakeFiles/fm1_probe.dir/flags.make
follow:
	@clang++ $(CXX_DEFINES) $(CXX_INCLUDES) $(CXX_FLAGS) -I../../plugin -I../../engines/skiff -I../../firmwares/skiff -c ../../tests/skiff_follow_test.cpp -o follow.o
MAKE
make -f follow.mk follow
python3 - <<'PY'
from pathlib import Path
import shlex,subprocess
args=shlex.split(Path("CMakeFiles/fm1_probe.dir/link.txt").read_text())
args[args.index("CMakeFiles/fm1_probe.dir/tests/fm1_probe.cpp.o")]="follow.o"
args[args.index("-o")+1]="follow-test"
subprocess.run(args+["libfm1_skiff.a"],check=True)
PY
./follow-test "$1" "$2"
