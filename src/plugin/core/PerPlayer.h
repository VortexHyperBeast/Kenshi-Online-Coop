// PerPlayer.h - per-player bookkeeping for 3-4 player sessions (protocol 56).
// Pure, zero game/Win32 deps, so prototest can pin it.
//
// Several channels were written for "host + ONE join": the host kept the join's
// latest speed request, the latest clock report, one stale-sequence guard. With
// more joins those single slots get overwritten by whoever spoke last, and the
// stale guard compares one player's sequence numbers against another's and drops
// real packets. These helpers keep one slot per player id instead. With a single
// join every helper reduces to exactly the old single-slot behaviour.

#ifndef COOP_PER_PLAYER_H
#define COOP_PER_PLAYER_H

#include "../../netproto/Wire.h"

namespace coop {

// Slot for a packet's author id. Id 0 arriving at the HOST can only be a join
// that has not had its WELCOME yet, i.e. the classic single join: slot 1.
inline u32 joinSlot(u32 ownerId) {
    return (ownerId >= 1 && ownerId < MAX_PLAYERS) ? ownerId : 1u;
}

// Stale-packet guard, one newest-seq per sender. Same rule as the old single
// guard ("seq 0 or first sight always passes; otherwise it must move forward"),
// compared in 32-bit signed space so it is wrap-safe on every compiler.
struct PeerSeqGuard {
    u32 seen[MAX_PLAYERS];
    PeerSeqGuard() { reset(); }
    void reset() { for (u32 i = 0; i < MAX_PLAYERS; ++i) seen[i] = 0; }
    bool accept(u32 ownerId, u32 seq) {
        if (ownerId >= MAX_PLAYERS) return true; // unknown sender: no guard
        u32& s = seen[ownerId];
        if (seq != 0 && s != 0 && (int)(seq - s) <= 0) return false;
        s = seq;
        return true;
    }
    // A player who left may come back under the same id with a fresh counter.
    void drop(u32 ownerId) { if (ownerId < MAX_PLAYERS) seen[ownerId] = 0; }
};

// Host side of the consensus game speed: every join's latest request + combat
// bit. effective = min(host, every join), so "anyone can pause or slow down,
// everyone must agree to speed up"; the combat cap applies if anyone fights.
struct SpeedVotes {
    float req[MAX_PLAYERS];    // -1 = no request from that player yet
    bool  combat[MAX_PLAYERS];
    SpeedVotes() { reset(); }
    void reset() { for (u32 i = 0; i < MAX_PLAYERS; ++i) { req[i] = -1.0f; combat[i] = false; } }
    void set(u32 ownerId, float r, bool c) { u32 k = joinSlot(ownerId); req[k] = r; combat[k] = c; }
    float get(u32 ownerId) const { return req[joinSlot(ownerId)]; }
    bool  getCombat(u32 ownerId) const { return combat[joinSlot(ownerId)]; }
    void drop(u32 ownerId) { u32 k = joinSlot(ownerId); req[k] = -1.0f; combat[k] = false; }
    // Lowest request among the joins that have voted, or -1 if none has.
    float minReq() const {
        float m = -1.0f;
        for (u32 i = 1; i < MAX_PLAYERS; ++i)
            if (req[i] >= 0.0f && (m < 0.0f || req[i] < m)) m = req[i];
        return m;
    }
    bool anyCombat() const {
        for (u32 i = 1; i < MAX_PLAYERS; ++i) if (combat[i]) return true;
        return false;
    }
};

// Host side of the game-clock brake: every join's latest reported clock. The
// host brakes for the join that is furthest BEHIND, considering only reports
// fresher than maxAgeMs (a player who went quiet must not hold the brake).
struct PeerClockReports {
    double        hours[MAX_PLAYERS];
    unsigned long atMs[MAX_PLAYERS]; // 0 = never
    PeerClockReports() { reset(); }
    void reset() { for (u32 i = 0; i < MAX_PLAYERS; ++i) { hours[i] = -1.0; atMs[i] = 0; } }
    void set(u32 ownerId, double h, unsigned long nowMs) {
        u32 k = joinSlot(ownerId); hours[k] = h; atMs[k] = nowMs;
    }
    void drop(u32 ownerId) { u32 k = joinSlot(ownerId); hours[k] = -1.0; atMs[k] = 0; }
    // Earliest (most behind) fresh clock; false if no fresh report.
    bool slowest(unsigned long nowMs, unsigned long maxAgeMs, double* out) const {
        bool have = false; double m = 0.0;
        for (u32 i = 1; i < MAX_PLAYERS; ++i) {
            if (atMs[i] == 0 || hours[i] < 0.0) continue;
            if ((unsigned long)(nowMs - atMs[i]) > maxAgeMs) continue;
            if (!have || hours[i] < m) { m = hours[i]; have = true; }
        }
        if (have && out) *out = m;
        return have;
    }
};

// Latest camera centre per OTHER player (protocol 43 hints), so NPC interest
// follows every player's view instead of whoever sent the last hint.
struct PeerCams {
    float         pos[MAX_PLAYERS][3];
    unsigned long atMs[MAX_PLAYERS]; // 0 = never
    PeerCams() { reset(); }
    void reset() { for (u32 i = 0; i < MAX_PLAYERS; ++i) { pos[i][0] = pos[i][1] = pos[i][2] = 0.0f; atMs[i] = 0; } }
    void set(u32 ownerId, float x, float y, float z, unsigned long nowMs) {
        if (ownerId >= MAX_PLAYERS) return;
        pos[ownerId][0] = x; pos[ownerId][1] = y; pos[ownerId][2] = z; atMs[ownerId] = nowMs;
    }
    void drop(u32 ownerId) { if (ownerId < MAX_PLAYERS) atMs[ownerId] = 0; }
    // Copy the fresh cameras (newer than maxAgeMs) into out[3*k], most recent
    // first; returns how many (at most maxOut).
    unsigned int fresh(unsigned long nowMs, unsigned long maxAgeMs, float* out,
                       unsigned int maxOut) const {
        unsigned int n = 0;
        bool used[MAX_PLAYERS] = { false };
        while (n < maxOut) {
            int best = -1;
            for (u32 i = 0; i < MAX_PLAYERS; ++i) {
                if (used[i] || atMs[i] == 0) continue;
                if ((unsigned long)(nowMs - atMs[i]) > maxAgeMs) continue;
                if (best < 0 || (long)(atMs[i] - atMs[best]) > 0) best = (int)i;
            }
            if (best < 0) break;
            used[best] = true;
            out[n * 3 + 0] = pos[best][0]; out[n * 3 + 1] = pos[best][1]; out[n * 3 + 2] = pos[best][2];
            ++n;
        }
        return n;
    }
};

// Host side (protocol 56): where one join's players are, for filtering the
// host's world-NPC stream per join in a 3-4 player session. Anchors are the
// join's own squad positions (from its entity batches) and its camera hint,
// on the ground plane (x,z). Two generations are kept so the set never empties
// between batches. Not fresh (nothing heard for a while) means "send that join
// everything" - the safe answer.
struct PlayerAnchors {
    enum { CAP = 32 };
    float a[2][CAP][2];
    unsigned int n[2];
    unsigned int cur;
    unsigned long genMs, seenMs, camMs;
    float cam[2];
    PlayerAnchors() { reset(); }
    void reset() { n[0] = n[1] = 0; cur = 0; genMs = seenMs = camMs = 0; cam[0] = cam[1] = 0.0f; }
    // One squad position. Positions within MERGE of an anchor already in this
    // generation are folded into it (a squad standing together is one anchor).
    void notePos(unsigned long nowMs, float x, float z) {
        const float MERGE = 60.0f;
        if (seenMs == 0 || (unsigned long)(nowMs - genMs) >= 1000) {
            cur ^= 1u; n[cur] = 0; genMs = nowMs;  // previous generation stays readable
        }
        seenMs = nowMs;
        for (unsigned int i = 0; i < n[cur]; ++i) {
            float dx = a[cur][i][0] - x, dz = a[cur][i][1] - z;
            if (dx * dx + dz * dz <= MERGE * MERGE) return;
        }
        if (n[cur] < CAP) { a[cur][n[cur]][0] = x; a[cur][n[cur]][1] = z; ++n[cur]; }
    }
    void noteCam(unsigned long nowMs, float x, float z) { cam[0] = x; cam[1] = z; camMs = nowMs ? nowMs : 1; }
    bool fresh(unsigned long nowMs, unsigned long maxAgeMs) const {
        return seenMs != 0 && (unsigned long)(nowMs - seenMs) <= maxAgeMs && (n[0] + n[1]) > 0;
    }
    bool isNear(unsigned long nowMs, float x, float z, float r, unsigned long camAgeMs) const {
        const float r2 = r * r;
        for (unsigned int g = 0; g < 2; ++g)
            for (unsigned int i = 0; i < n[g]; ++i) {
                float dx = a[g][i][0] - x, dz = a[g][i][1] - z;
                if (dx * dx + dz * dz <= r2) return true;
            }
        if (camMs != 0 && (unsigned long)(nowMs - camMs) <= camAgeMs) {
            float dx = cam[0] - x, dz = cam[1] - z;
            if (dx * dx + dz * dz <= r2) return true;
        }
        return false;
    }
};

} // namespace coop

#endif // COOP_PER_PLAYER_H
