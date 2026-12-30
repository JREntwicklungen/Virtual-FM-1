#!/usr/bin/env bash
# macOS, Release AU with CMake Unix Makefiles. Exercise the shipping shared code.
set -euo pipefail
cd "$(dirname "$0")/../build-skiff-local/build"
cat > web-test.mk <<'MAKE'
include CMakeFiles/VirtualFM1.dir/flags.make
check:
	@clang++ $(CXX_DEFINES) $(CXX_INCLUDES) $(CXX_FLAGS) -fobjc-arc -c ../../tests/skiff_web_test.mm -o web-test.o
MAKE
make -f web-test.mk check
python3 - <<'PY'
import shlex, subprocess
from pathlib import Path
a=shlex.split(Path("CMakeFiles/VirtualFM1_AU.dir/link.txt").read_text())
a=[x for x in a if not x.endswith(".o") and x!="-bundle"]
a[a.index("-o")+1:a.index("-o")+2]=["web-test","web-test.o"]
subprocess.run(a,check=True)
PY
export FM1_DATA_DIR="$(mktemp -d "$PWD/web-check.XXXXXX")" FM1_NO_DEVICE=1
./web-test
