// ============================================================================
// tests/unit/test_first_send_gate.cpp
// FirstSendGate (core/first_send_gate.h): the process's first web request is
// made by one thread, alone.
//
// WHAT THIS CAN AND CANNOT PIN. The crash the gate exists for is a race inside
// ReShade 5.3.0-6.7.3's socket hooks (two threads' first sends at the same
// moment; "unknown+0x0" under OPENGL32.dll in the crash reports). That needs
// ReShade and Windows and is a matter of nanoseconds, so no headless test can
// reproduce it. What is testable is the ORDERING the gate promises, which is
// the whole of our side of it:
//   - while the first request is in flight, nobody else sends
//   - once it has been sent the gate is open for good and costs nothing
//   - a first request that never reached the network hands the role on,
//     because nothing has been through the hooks yet
//   - a hung first request loses its turn to ONE waiter after a bounded wait;
//     the others stay behind that one, so it is never two first sends at once
//   - shutdown releases every waiter at once
// ============================================================================
#include "doctest.h"

#include "../../mxbmrp3/core/first_send_gate.h"

#include <atomic>
#include <chrono>
#include <thread>

namespace {

using Clock = std::chrono::steady_clock;
using Ms = std::chrono::milliseconds;

int elapsedMs(Clock::time_point start) {
    return static_cast<int>(std::chrono::duration_cast<Ms>(Clock::now() - start).count());
}

// Long enough that a waiter which wrongly ran through would be seen, short
// enough to keep the suite fast.
constexpr int LONG_WAIT_MS = 5000;

}  // namespace

TEST_CASE("FirstSendGate: the first caller is the sender, and a sent request opens the gate for good") {
    FirstSendGate gate;
    CHECK_FALSE(gate.isOpen());
    const unsigned turn = gate.enter();   // first: must report back
    CHECK(turn != 0);
    gate.finish(turn, true);
    CHECK(gate.isOpen());
    CHECK(gate.enter() == 0);       // everyone after just sends
    CHECK(gate.enter(0) == 0);
}

TEST_CASE("FirstSendGate: a second sender waits until the first request has been sent") {
    FirstSendGate gate;
    const unsigned first = gate.enter();
    REQUIRE(first != 0);

    std::atomic<bool> secondThrough{false};
    std::atomic<bool> secondWasFirst{true};
    std::thread second([&]() {
        secondWasFirst = gate.enter(LONG_WAIT_MS) != 0;
        secondThrough = true;
    });

    // The second must still be held while the first is in flight.
    std::this_thread::sleep_for(Ms(100));
    CHECK_FALSE(secondThrough.load());

    gate.finish(first, true);
    second.join();
    CHECK(secondThrough.load());
    CHECK_FALSE(secondWasFirst.load());   // it never had the first-sender role
}

TEST_CASE("FirstSendGate: a first request that never went out hands the role to the next caller") {
    FirstSendGate gate;
    const unsigned first = gate.enter();
    REQUIRE(first != 0);

    std::atomic<unsigned> waiterTurn{0};
    std::thread waiter([&]() { waiterTurn = gate.enter(LONG_WAIT_MS); });
    std::this_thread::sleep_for(Ms(50));

    gate.finish(first, false);            // offline: nothing reached the network
    waiter.join();
    CHECK(waiterTurn.load() != 0);        // so the waiter is now the first sender
    CHECK(waiterTurn.load() != first);
    CHECK_FALSE(gate.isOpen());
    gate.finish(waiterTurn.load(), true);
    CHECK(gate.isOpen());
}

TEST_CASE("FirstSendGate: a hung first request loses its turn to ONE waiter, the rest stay behind it") {
    FirstSendGate gate;
    const unsigned hung = gate.enter();   // never reports back in time
    REQUIRE(hung != 0);

    // The waiter sits its bounded wait out, then becomes the sender itself.
    const auto start = Clock::now();
    const unsigned second = gate.enter(80);
    const int waited = elapsedMs(start);
    CHECK(second != 0);
    CHECK(second != hung);
    CHECK(waited >= 60);
    CHECK(waited < 2000);
    // The gate did NOT open: releasing every waiter here would start their
    // first sends together, which is the race the gate exists to prevent.
    CHECK_FALSE(gate.isOpen());

    // A third caller is held behind the second, not let through with it.
    std::atomic<bool> thirdThrough{false};
    std::thread third([&]() {
        gate.enter(LONG_WAIT_MS);
        thirdThrough = true;
    });
    std::this_thread::sleep_for(Ms(100));
    CHECK_FALSE(thirdThrough.load());

    // The hung sender failing late must not free the turn it no longer holds.
    gate.finish(hung, false);
    std::this_thread::sleep_for(Ms(100));
    CHECK_FALSE(thirdThrough.load());

    gate.finish(second, true);
    third.join();
    CHECK(thirdThrough.load());
    CHECK(gate.isOpen());
}

TEST_CASE("FirstSendGate: a sender that lost its turn still opens the gate when its request goes out") {
    FirstSendGate gate;
    const unsigned slow = gate.enter();
    REQUIRE(slow != 0);
    const unsigned second = gate.enter(20);   // takes over after 20 ms
    REQUIRE(second != 0);
    gate.finish(slow, true);                  // the slow request made it after all
    CHECK(gate.isOpen());
    CHECK(gate.enter(LONG_WAIT_MS) == 0);
    gate.finish(second, false);               // and a late failure changes nothing
    CHECK(gate.isOpen());
}

TEST_CASE("FirstSendGate: open() releases a waiter at once (shutdown must not sit out the wait)") {
    FirstSendGate gate;
    const unsigned first = gate.enter();
    REQUIRE(first != 0);

    std::atomic<bool> through{false};
    const auto start = Clock::now();
    std::thread waiter([&]() {
        gate.enter(LONG_WAIT_MS);
        through = true;
    });
    std::this_thread::sleep_for(Ms(50));
    CHECK_FALSE(through.load());

    gate.open();
    waiter.join();
    CHECK(through.load());
    CHECK(elapsedMs(start) < LONG_WAIT_MS / 2);

    // The stale first sender reporting late changes nothing.
    gate.finish(first, false);
    CHECK(gate.isOpen());
}
