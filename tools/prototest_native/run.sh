#!/bin/sh
# Run the pure (no Win32, no game) sections of src/prototest natively with gcc:
# wire struct sizes + round trips, ownership ranks, the protocol-56 multiplayer
# helpers, and the change gate. The full prototest.exe needs Windows (it also
# exercises SaveXfer's file I/O); this is for quick checks on Linux/macOS/CI.
# Usage: tools/prototest_native/run.sh
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
OUT=${TMPDIR:-/tmp}/prototest_native
mkdir -p "$OUT"
python3 - "$REPO/src/prototest/main.cpp" "$OUT/main.cpp" <<'PY'
import sys
src = open(sys.argv[1]).read()
def grab(start, end):
    i = src.index(start); return src[i:src.index(end, i)]
body = (grab('static int g_failed', '// ---- 1. Wire contract')
        + grab('// ---- 1. Wire contract', 'static void testRoundTrips')
        + grab('static void testRoundTrips', 'static void testFraming')
        + grab('static bool ranksAre', '// ---- 7. SteamID64')
        + grab('static void testChangeGate', 'int main()'))
head = '\n'.join('#include ' + h for h in [
    '<cstdio>', '<cstring>', '<set>', '<string>', '"netproto/Wire.h"',
    '"netproto/ContentHash.h"', '"plugin/core/OwnRanks.h"',
    '"plugin/core/PerPlayer.h"', '"plugin/sync/ChangeGate.h"'])
open(sys.argv[2], 'w').write(head + '\nusing namespace coop;\n' + body + r'''
int main() {
    testSizes(); testRoundTrips(); testOwnRanks(); testMultiplayer(); testChangeGate();
    std::printf("\nprototest_native: %d/%d checks passed%s\n", g_total - g_failed, g_total,
                g_failed ? " - FAIL" : " - PASS");
    return g_failed ? 1 : 0;
}
''')
PY
g++ -std=gnu++98 -Wall -Wno-unused -D__int64="long long" -I"$REPO/src" "$OUT/main.cpp" -o "$OUT/prototest_native"
"$OUT/prototest_native" | grep -E "FAIL|checks passed"
