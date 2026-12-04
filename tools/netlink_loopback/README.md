# netlink_loopback

Runs the real `src/plugin/net/NetLink.cpp` natively on Linux as one host and
several joins over UDP on 127.0.0.1, and checks the protocol-56 player list and
host relay (ids, roster edges, relay / no-relay, spoofing, leave, slot reuse,
session full, and the 2-player default). The game is not involved.

`shim/windows.h` maps the handful of Win32 calls NetLink uses onto pthreads;
`stubs.cpp` replaces logging and the Steam layer (UDP only).

```sh
# ENet with our patches applied (see third_party/enet/README.md)
tools/netlink_loopback/run.sh path/to/enet      # add -v for the net log
```
