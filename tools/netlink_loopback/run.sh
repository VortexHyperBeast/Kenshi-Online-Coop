#!/bin/sh
# Build and run the NetLink loopback test natively on Linux (gcc + pthreads).
# Usage: tools/netlink_loopback/run.sh [path/to/enet] [-v]
# ENet must be the vendored version with our patches applied
# (third_party/enet/patches); it is not committed, see third_party/enet/README.md.
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
REPO=$(cd "$HERE/../.." && pwd)
ENET=${1:-$REPO/third_party/enet/enet}
OUT=${TMPDIR:-/tmp}/netlink_loopback
mkdir -p "$OUT"
for f in callbacks compress host list packet peer protocol unix; do
  gcc -O1 -w -c "$ENET/$f.c" -I"$ENET/include" -DHAS_SOCKLEN_T -o "$OUT/enet_$f.o"
done
g++ -std=gnu++98 -O1 -Wall -Wno-unused-function -Wno-unused-variable \
  -I"$HERE/shim" -I"$ENET/include" -I"$REPO/src" -I"$REPO/src/plugin" \
  "$HERE/main.cpp" "$HERE/stubs.cpp" "$REPO/src/plugin/net/NetLink.cpp" \
  "$OUT"/enet_*.o -lpthread -o "$OUT/netlink_loopback"
"$OUT/netlink_loopback" ${2:-}
