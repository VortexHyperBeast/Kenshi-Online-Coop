// netlink_loopback - runs the REAL NetLink (src/plugin/net/NetLink.cpp) as one
// host and several joins over UDP on 127.0.0.1, natively on Linux, and checks the
// protocol-56 player list + host relay end to end:
//   * the host hands out ids 1..maxPlayers-1, lowest free first, and refuses
//     a join once the session is full;
//   * every join learns about every other join (roster connect/leave edges);
//   * join-authored state (entity batches, events) reaches the other joins via
//     the host, while host-addressed requests (save req, combat hit) do not, and
//     a join cannot relay a packet stamped with someone else's id;
//   * a 2-player session behaves as before (nothing relayed, 3rd join refused).
// The game itself is NOT involved: this tests the network layer only.
// Build + run: tools/netlink_loopback/run.sh   (see README.md there)
#include <cstdio>
#include <cstring>
#include <set>
#include <map>
#include <deque>
#include <string>
#include "net/NetLink.h"

namespace coop { extern bool g_verbose; }
using namespace coop;

static int g_fail = 0, g_total = 0;
#define CHECK(name, cond) do { ++g_total; if (cond) std::printf("  ok   %s\n", name); \
    else { std::printf("  FAIL %s\n", name); ++g_fail; } } while (0)

struct Node {
    std::string   name;
    Inbound       in;
    NetLink       net;
    std::set<u32> present;                 // from connect/leave edges
    std::multiset<u32> leftIds;
    std::set<u32> entityOwners;            // owners of entity batches received
    std::map<u32, unsigned> eventsFrom;    // event ownerId -> count
    unsigned      saveReqs, combatHits;
    Node(const char* n) : name(n), saveReqs(0), combatHits(0) {}
    void pump() {
        std::deque<u32> c, l;
        in.drainConnects(c); in.drainLeaves(l);
        for (size_t i = 0; i < c.size(); ++i) present.insert(c[i]);
        for (size_t i = 0; i < l.size(); ++i) {
            leftIds.insert(l[i]);
            if (l[i] == OWNER_ID_ALL) present.clear(); else present.erase(l[i]);
        }
        std::deque<InboundEntity> e; in.drainEntities(e);
        for (size_t i = 0; i < e.size(); ++i) entityOwners.insert(e[i].ownerId);
        std::deque<InboundEvent> ev; in.drainEvents(ev);
        for (size_t i = 0; i < ev.size(); ++i) eventsFrom[ev[i].ownerId]++;
        std::deque<InboundSaveReq> sr; in.drainSaveReqs(sr); saveReqs += (unsigned)sr.size();
        std::deque<InboundCombatHit> ch; in.drainCombatHits(ch); combatHits += (unsigned)ch.size();
    }
    void publish() { // one owned entity stamped with our id
        EntityState s; std::memset(&s, 0, sizeof(s));
        net.setOwnedEntities(net.localId(), &s, 1);
    }
};

// Generous windows: these run on loaded CI boxes too, and ENet's reliable
// resend timers are in the hundreds of ms.
static void pumpAll(Node** n, int count, int ms) {
    for (int t = 0; t < ms; t += 20) {
        for (int i = 0; i < count; ++i) if (n[i]) n[i]->pump();
        Sleep(20);
    }
    for (int i = 0; i < count; ++i) if (n[i]) n[i]->pump();
}

static bool waitId(Node** all, int count, Node& j, int ms) {
    for (int t = 0; t < ms; t += 50) { pumpAll(all, count, 50); if (j.net.localId() != 0) return true; }
    return false;
}

static EventPacket mkEvent(u32 owner, u32 id) {
    EventPacket e; std::memset(&e, 0, sizeof(e));
    e.type = (u8)PKT_EVENT; e.event = 1; e.ownerId = owner; e.eventId = id; return e;
}

static void fourPlayers() {
    std::printf("== 4-player session (maxPlayers=4) ==\n");
    const int PORT = 28111;
    Node h("host"), a("joinA"), b("joinB"), c("joinC");
    Node* all[5] = { &h, &a, &b, &c, 0 };
    h.net.setMaxPlayers(4);
    CHECK("host starts", h.net.startHost(PORT, &h.in));
    Sleep(100);
    a.net.startClient("127.0.0.1", PORT, &a.in);
    CHECK("join A admitted", waitId(all, 4, a, 5000));
    b.net.startClient("127.0.0.1", PORT, &b.in);
    CHECK("join B admitted", waitId(all, 4, b, 5000));
    c.net.startClient("127.0.0.1", PORT, &c.in);
    CHECK("join C admitted", waitId(all, 4, c, 5000));
    pumpAll(all, 4, 500);
    std::printf("    ids: A=%u B=%u C=%u\n", a.net.localId(), b.net.localId(), c.net.localId());
    CHECK("joins learn the session size (4) from the WELCOME",
          a.net.sessionSize() == 4 && b.net.sessionSize() == 4 && c.net.sessionSize() == 4);
    CHECK("ids are 1,2,3 in join order",
          a.net.localId() == 1 && b.net.localId() == 2 && c.net.localId() == 3);
    std::set<u32> hs; hs.insert(1); hs.insert(2); hs.insert(3);
    CHECK("host sees joins {1,2,3}", h.present == hs);
    std::set<u32> as; as.insert(0); as.insert(2); as.insert(3);
    std::set<u32> bs; bs.insert(0); bs.insert(1); bs.insert(3);
    std::set<u32> cs; cs.insert(0); cs.insert(1); cs.insert(2);
    CHECK("A sees {host,B,C} (B and C via roster)", a.present == as);
    CHECK("B sees {host,A,C}", b.present == bs);
    CHECK("C sees {host,A,B}", c.present == cs);

    // Entity batches: everyone publishes; each node should see all the others.
    for (int i = 0; i < 4; ++i) all[i]->publish();
    pumpAll(all, 4, 600);
    std::set<u32> ha; ha.insert(1); ha.insert(2); ha.insert(3);
    CHECK("host receives entity batches from A,B,C", h.entityOwners == ha);
    CHECK("A receives entity batches from host,B,C (B,C relayed)", a.entityOwners == as);
    CHECK("B receives entity batches from host,A,C", b.entityOwners == bs);
    CHECK("C receives entity batches from host,A,B", c.entityOwners == cs);

    // Reliable event from B reaches host, A and C exactly once each.
    b.net.queueEvent(mkEvent(2, 1));
    pumpAll(all, 4, 800);
    CHECK("B's event reaches host once", h.eventsFrom[2] == 1);
    CHECK("B's event relayed to A once", a.eventsFrom[2] == 1);
    CHECK("B's event relayed to C once", c.eventsFrom[2] == 1);
    CHECK("B does not get its own event back", b.eventsFrom[2] == 0);

    // Host-addressed requests are NOT relayed.
    SaveReqPacket sr; std::memset(&sr, 0, sizeof(sr));
    sr.type = (u8)PKT_SAVE_REQ; sr.ownerId = 2; b.net.queueSaveReq(sr);
    CombatHitPacket hit; std::memset(&hit, 0, sizeof(hit));
    hit.type = (u8)PKT_COMBAT_HIT; hit.ownerId = 2; b.net.queueCombatHit(hit);
    pumpAll(all, 4, 800);
    CHECK("save request reaches the host", h.saveReqs == 1);
    CHECK("save request NOT relayed to other joins", a.saveReqs == 0 && c.saveReqs == 0);
    CHECK("combat hit reaches the host", h.combatHits == 1);
    CHECK("combat hit NOT relayed to other joins", a.combatHits == 0 && c.combatHits == 0);

    // Spoofing: C sends an event claiming to be A. Host still gets it (as
    // before), but it is not relayed to the other joins.
    c.net.queueEvent(mkEvent(1, 77));
    pumpAll(all, 4, 800);
    CHECK("spoofed event not relayed to B", b.eventsFrom[1] == 0);

    // Host events still go to everyone.
    h.net.queueEvent(mkEvent(0, 5));
    pumpAll(all, 4, 800);
    CHECK("host event reaches A,B,C", a.eventsFrom[0] == 1 && b.eventsFrom[0] == 1 && c.eventsFrom[0] == 1);

    // B leaves: host and the other joins get a leave edge for id 2.
    b.net.stop();
    for (int t = 0; t < 8000 && h.present.count(2); t += 100) pumpAll(all, 4, 100);
    pumpAll(all, 4, 800);
    CHECK("host sees B leave", h.present.count(2) == 0 && h.leftIds.count(2) == 1);
    CHECK("A gets a leave edge for B", a.present.count(2) == 0 && a.leftIds.count(2) == 1);
    CHECK("C gets a leave edge for B", c.present.count(2) == 0 && c.leftIds.count(2) == 1);
    CHECK("A still sees host and C", a.present.count(0) == 1 && a.present.count(3) == 1);

    // A new player takes the freed slot (lowest free id = 2).
    Node d("joinD"); all[1] = &a; all[2] = &d;
    d.net.startClient("127.0.0.1", PORT, &d.in);
    CHECK("join D admitted", waitId(all, 4, d, 5000));
    pumpAll(all, 4, 500);
    CHECK("D reuses freed id 2", d.net.localId() == 2);
    CHECK("A learns about D", a.present.count(2) == 1);
    std::set<u32> ds; ds.insert(0); ds.insert(1); ds.insert(3);
    CHECK("D sees {host,A,C}", d.present == ds);

    // Session is full (host + 3): a 5th player is refused.
    Node e("joinE"); Node* all5[5] = { &h, &a, &d, &c, &e };
    e.net.startClient("127.0.0.1", PORT, &e.in);
    pumpAll(all5, 5, 1500);
    CHECK("5th player refused while full", e.net.localId() == 0);
    CHECK("refusal does not disturb the others", h.present.size() == 3 && a.present.size() == 3);
    e.net.stop();
    a.net.stop(); c.net.stop(); d.net.stop(); h.net.stop();
}

static void twoPlayers() {
    std::printf("== classic 2-player session (maxPlayers=2, the default) ==\n");
    const int PORT = 28112;
    Node h("host"), a("joinA"), b("joinB");
    Node* all[3] = { &h, &a, &b };
    CHECK("host starts", h.net.startHost(PORT, &h.in));
    Sleep(100);
    a.net.startClient("127.0.0.1", PORT, &a.in);
    CHECK("join A admitted", waitId(all, 2, a, 5000));
    CHECK("A is id 1", a.net.localId() == 1);
    CHECK("A learns the classic session size (2)", a.net.sessionSize() == 2);
    b.net.startClient("127.0.0.1", PORT, &b.in);
    pumpAll(all, 3, 1500);
    CHECK("a 3rd player is refused by default", b.net.localId() == 0);
    std::set<u32> as; as.insert(0);
    CHECK("A only ever sees the host", a.present == as);
    h.publish(); a.publish();
    pumpAll(all, 3, 500);
    std::set<u32> one; one.insert(1);
    CHECK("host receives A's entities", h.entityOwners == one);
    CHECK("A receives the host's entities", a.entityOwners == as);
    b.net.stop();

    // A's game "crashes": the socket goes away without a disconnect, so the
    // host still holds A's slot until ENet times it out. A restarted A must get
    // back in well before that, in the same slot (id 1).
    a.net.stop();
    Sleep(3500); // silent long enough to count as dead
    Node a2("joinA2"); Node* all2[3] = { &h, &a2, 0 };
    a2.net.startClient("127.0.0.1", PORT, &a2.in);
    CHECK("restarted A re-admitted before the host's timeout", waitId(all2, 2, a2, 4000));
    CHECK("restarted A gets its old id 1 back", a2.net.localId() == 1);
    CHECK("host never saw a leave for the dead connection", h.leftIds.count(1) == 0);
    a2.net.stop();
    for (int t = 0; t < 40000 && h.present.count(1); t += 100) pumpAll(all2, 2, 100);
    CHECK("host sees A leave", h.present.empty());
    h.net.stop();
}

int main(int argc, char** argv) {
    if (argc > 1 && std::strcmp(argv[1], "-v") == 0) coop::g_verbose = true;
    std::printf("netlink_loopback: protocol v%u, MAX_PLAYERS=%u\n",
                (unsigned)PROTOCOL_VERSION, (unsigned)MAX_PLAYERS);
    twoPlayers();
    fourPlayers();
    std::printf("\nnetlink_loopback: %d/%d checks passed%s\n",
                g_total - g_fail, g_total, g_fail ? " - FAIL" : " - PASS");
    return g_fail ? 1 : 0;
}
