// Link stubs for the loopback test: logging to stdout (only with -v) and an
// inert Steam layer (the test runs the plain UDP transport).
#include <cstdio>
#include <cstring>
#include <ctime>
namespace coop {
bool g_verbose = false;
unsigned long wallClockMs() { timespec ts; clock_gettime(CLOCK_REALTIME, &ts);
    return (unsigned long)((ts.tv_sec % 86400) * 1000 + ts.tv_nsec / 1000000); }
void logLine(const char* m)    { if (g_verbose) std::printf("    log: %s\n", m); }
void logErrLine(const char* m) { std::printf("    ERR: %s\n", m); }
namespace steamp2p {
void tick() {}
bool installEnetHooks(int) { return false; }
void removeEnetHooks() {}
}
}
