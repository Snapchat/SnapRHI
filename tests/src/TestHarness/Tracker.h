//
//  Tracker.h
//  unitest-catch2
//
//  A type that counts live instances and tracks copy / move operations.
//  Used by container tests to verify that the container destroys, copies and
//  moves elements correctly.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#pragma once

#include <type_traits>

namespace test_harness {

struct Tracker {
    static inline int liveCount = 0;
    static inline int copyCount = 0;
    static inline int moveCount = 0;

    int value = 0;

    Tracker() {
        ++liveCount;
    }
    explicit Tracker(int v) : value(v) {
        ++liveCount;
    }
    Tracker(const Tracker& other) : value(other.value) {
        ++liveCount;
        ++copyCount;
    }
    Tracker(Tracker&& other) noexcept : value(other.value) {
        other.value = -1;
        ++liveCount;
        ++moveCount;
    }
    Tracker& operator=(const Tracker& other) {
        value = other.value;
        ++copyCount;
        return *this;
    }
    Tracker& operator=(Tracker&& other) noexcept {
        value = other.value;
        other.value = -1;
        ++moveCount;
        return *this;
    }
    ~Tracker() {
        --liveCount;
    }

    static void resetCounters() {
        liveCount = 0;
        copyCount = 0;
        moveCount = 0;
    }
};

// Container tests (e.g. inplace_vector raw storage, small_vector lifetime) rely on non-trivial destruction.
static_assert(!std::is_trivially_destructible_v<Tracker>);

} // namespace test_harness
