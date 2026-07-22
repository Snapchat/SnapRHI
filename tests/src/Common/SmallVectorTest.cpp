//
//  SmallVectorTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::common::small_vector — inline storage,
//  heap fallback, growth, copy/move semantics, comparison and resize.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/common/small_vector.h"

#include "TestHarness/Tracker.h"

#include <algorithm>
#include <catch2/catch.hpp>
#include <cstdint>
#include <functional>
#include <limits>
#include <memory>
#include <new>
#include <numeric>
#include <string>
#include <utility>
#include <vector>

using snap::rhi::common::small_vector;
using test_harness::Tracker;

TEST_CASE("small_vector — default construction is empty and inline", "[common][small_vector]") {
    small_vector<int, 4> v;
    CHECK(v.empty());
    CHECK(v.size() == 0);
    CHECK(v.capacity() == 4);
    CHECK(v.is_small());
    CHECK(v.begin() == v.end());
}

TEST_CASE("small_vector — push_back below inline capacity stays inline", "[common][small_vector]") {
    small_vector<int, 4> v;
    v.push_back(1);
    v.push_back(2);
    v.push_back(3);

    REQUIRE(v.size() == 3);
    CHECK(v.capacity() == 4);
    CHECK(v.is_small());
    CHECK(v[0] == 1);
    CHECK(v[1] == 2);
    CHECK(v[2] == 3);
    CHECK(v.front() == 1);
    CHECK(v.back() == 3);
}

TEST_CASE("small_vector — exceeding inline capacity spills to heap", "[common][small_vector]") {
    small_vector<int, 2> v;
    v.push_back(1);
    v.push_back(2);
    REQUIRE(v.is_small());

    v.push_back(3);
    CHECK_FALSE(v.is_small());
    CHECK(v.size() == 3);
    CHECK(v.capacity() >= 3);
    CHECK(v[0] == 1);
    CHECK(v[1] == 2);
    CHECK(v[2] == 3);
}

TEST_CASE("small_vector — capacity grows geometrically", "[common][small_vector]") {
    small_vector<int, 2> v;
    for (int i = 0; i < 100; ++i) {
        v.push_back(i);
    }
    REQUIRE(v.size() == 100);
    CHECK_FALSE(v.is_small());
    for (int i = 0; i < 100; ++i) {
        CHECK(v[i] == i);
    }
}

TEST_CASE("small_vector — emplace_back constructs in place and returns reference", "[common][small_vector]") {
    small_vector<std::pair<int, std::string>, 2> v;
    auto& ref = v.emplace_back(7, std::string{"hello"});
    CHECK(ref.first == 7);
    CHECK(ref.second == "hello");
    CHECK(&ref == &v.back());
}

TEST_CASE("small_vector — pop_back destroys the last element", "[common][small_vector]") {
    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> v;
        v.emplace_back(1);
        v.emplace_back(2);
        v.emplace_back(3); // spill to heap
        REQUIRE(Tracker::liveCount == 3);
        v.pop_back();
        CHECK(v.size() == 2);
        CHECK(Tracker::liveCount == 2);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("small_vector — clear destroys all elements but keeps capacity", "[common][small_vector]") {
    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> v;
        for (int i = 0; i < 5; ++i) {
            v.emplace_back(i);
        }
        REQUIRE(!v.is_small());
        const auto cap = v.capacity();
        v.clear();
        CHECK(v.empty());
        CHECK(v.capacity() == cap); // matches std::vector / LLVM SmallVector behavior
        CHECK(Tracker::liveCount == 0);
    }
}

TEST_CASE("small_vector — destructor releases all elements (inline and heap)", "[common][small_vector]") {
    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> inlineOnly;
        inlineOnly.emplace_back(1);
        inlineOnly.emplace_back(2);
        CHECK(Tracker::liveCount == 2);
    }
    CHECK(Tracker::liveCount == 0);

    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> heap;
        for (int i = 0; i < 10; ++i) {
            heap.emplace_back(i);
        }
        CHECK(Tracker::liveCount == 10);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("small_vector — copy construction (inline and heap source)", "[common][small_vector]") {
    SECTION("inline source") {
        small_vector<int, 4> src{1, 2, 3};
        small_vector<int, 4> dst = src;
        CHECK(dst.size() == 3);
        CHECK(dst.is_small());
        CHECK(std::equal(dst.begin(), dst.end(), src.begin()));
    }

    SECTION("heap source") {
        small_vector<int, 2> src{1, 2, 3, 4, 5};
        small_vector<int, 2> dst = src;
        REQUIRE(!src.is_small());
        CHECK(dst.size() == 5);
        CHECK_FALSE(dst.is_small());
        CHECK(std::equal(dst.begin(), dst.end(), src.begin()));
    }
}

TEST_CASE("small_vector — copy assignment overwrites destination", "[common][small_vector]") {
    small_vector<int, 4> a{1, 2, 3, 4, 5};
    small_vector<int, 4> b{9, 9};
    b = a;
    CHECK(b.size() == 5);
    CHECK(std::equal(b.begin(), b.end(), a.begin()));

    // Self-assignment must be a no-op.
    a = a;
    CHECK(a.size() == 5);
    CHECK(a[0] == 1);
    CHECK(a[4] == 5);
}

TEST_CASE("small_vector — move construction from heap steals the buffer", "[common][small_vector]") {
    small_vector<std::string, 2> src;
    src.emplace_back("alpha");
    src.emplace_back("beta");
    src.emplace_back("gamma"); // spill
    REQUIRE(!src.is_small());
    auto* srcData = src.data();

    small_vector<std::string, 2> dst = std::move(src);
    CHECK(dst.size() == 3);
    CHECK(dst.data() == srcData); // pointer stolen
    CHECK(dst[0] == "alpha");
    CHECK(dst[2] == "gamma");

    // Source is left empty and back on its inline buffer.
    CHECK(src.size() == 0);
    CHECK(src.is_small());
}

TEST_CASE("small_vector — move construction from inline storage is element-wise", "[common][small_vector]") {
    small_vector<std::string, 4> src;
    src.emplace_back("a");
    src.emplace_back("b");
    REQUIRE(src.is_small());

    small_vector<std::string, 4> dst = std::move(src);
    CHECK(dst.size() == 2);
    CHECK(dst.is_small());
    CHECK(dst[0] == "a");
    CHECK(dst[1] == "b");
    CHECK(src.size() == 0);
}

TEST_CASE("small_vector — move assignment releases existing storage", "[common][small_vector]") {
    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> dst;
        for (int i = 0; i < 5; ++i) {
            dst.emplace_back(i); // dst is on heap
        }
        small_vector<Tracker, 2> src;
        src.emplace_back(100);
        src.emplace_back(200); // src is inline

        dst = std::move(src);

        CHECK(dst.size() == 2);
        CHECK(dst[0].value == 100);
        CHECK(dst[1].value == 200);
        CHECK(src.size() == 0);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("small_vector — initializer_list constructor", "[common][small_vector]") {
    small_vector<int, 3> small{1, 2, 3};
    CHECK(small.size() == 3);
    CHECK(small.is_small());
    CHECK(small[0] == 1);
    CHECK(small[2] == 3);

    small_vector<int, 3> spilled{1, 2, 3, 4, 5};
    CHECK(spilled.size() == 5);
    CHECK_FALSE(spilled.is_small());
}

TEST_CASE("small_vector — iterator pair constructor", "[common][small_vector]") {
    std::vector<int> src{10, 20, 30, 40, 50};
    small_vector<int, 3> v(src.begin(), src.end());
    CHECK(v.size() == 5);
    CHECK_FALSE(v.is_small());
    CHECK(std::equal(v.begin(), v.end(), src.begin()));
}

TEST_CASE("small_vector — reserve grows but never shrinks", "[common][small_vector]") {
    small_vector<int, 4> v;
    v.reserve(2); // already covered by inline storage
    CHECK(v.capacity() == 4);
    CHECK(v.is_small());

    v.reserve(10);
    CHECK(v.capacity() >= 10);
    CHECK_FALSE(v.is_small());

    const auto cap = v.capacity();
    v.reserve(5); // smaller — must not shrink
    CHECK(v.capacity() == cap);
}

TEST_CASE("small_vector — resize grows, shrinks, and crosses the inline boundary", "[common][small_vector]") {
    small_vector<int, 3> v;
    v.resize(5);
    CHECK(v.size() == 5);
    CHECK_FALSE(v.is_small());
    for (int x : v) {
        CHECK(x == 0); // value-initialized
    }
    v.resize(2);
    CHECK(v.size() == 2);

    Tracker::resetCounters();
    {
        small_vector<Tracker, 2> tv;
        tv.resize(5);
        REQUIRE(Tracker::liveCount == 5);
        tv.resize(1);
        CHECK(Tracker::liveCount == 1);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("small_vector — at() bounds-checks and throws", "[common][small_vector]") {
    small_vector<int, 2> v{1, 2};
    CHECK(v.at(0) == 1);
    CHECK(v.at(1) == 2);
    CHECK_THROWS_AS(v.at(2), std::out_of_range);

    const auto& cv = v;
    CHECK(cv.at(0) == 1);
    CHECK_THROWS_AS(cv.at(5), std::out_of_range);
}

TEST_CASE("small_vector — front/back/data on heap storage", "[common][small_vector]") {
    small_vector<int, 1> v{10, 20, 30};
    REQUIRE(!v.is_small());
    CHECK(v.front() == 10);
    CHECK(v.back() == 30);
    CHECK(v.data()[1] == 20);
}

TEST_CASE("small_vector — iteration in both directions", "[common][small_vector]") {
    small_vector<int, 2> v{1, 2, 3, 4};
    int sum = std::accumulate(v.begin(), v.end(), 0);
    CHECK(sum == 10);

    std::vector<int> reversed(v.rbegin(), v.rend());
    REQUIRE(reversed.size() == 4);
    CHECK(reversed[0] == 4);
    CHECK(reversed[3] == 1);
}

TEST_CASE("small_vector — equality and ordering", "[common][small_vector]") {
    small_vector<int, 4> a{1, 2, 3};
    small_vector<int, 4> b{1, 2, 3};
    small_vector<int, 4> c{1, 2, 4};
    small_vector<int, 4> d{1, 2};

    CHECK(a == b);
    CHECK(a != c);
    CHECK(a < c);
    CHECK(c > a);
    CHECK(d < a);
}

TEST_CASE("small_vector — works with move-only types", "[common][small_vector]") {
    small_vector<std::unique_ptr<int>, 2> v;
    v.push_back(std::make_unique<int>(1));
    v.push_back(std::make_unique<int>(2));
    v.push_back(std::make_unique<int>(3)); // spill
    REQUIRE(v.size() == 3);
    CHECK_FALSE(v.is_small());
    CHECK(*v[0] == 1);
    CHECK(*v[2] == 3);

    small_vector<std::unique_ptr<int>, 2> moved = std::move(v);
    CHECK(moved.size() == 3);
    CHECK(*moved[1] == 2);
}

TEST_CASE("small_vector — preserves alignment of over-aligned types on heap", "[common][small_vector]") {
    struct alignas(32) Big {
        int v;
    };
    small_vector<Big, 1> v;
    for (int i = 0; i < 8; ++i) {
        v.push_back(Big{i});
    }
    REQUIRE(!v.is_small());
    for (const auto& b : v) {
        CHECK(reinterpret_cast<std::uintptr_t>(&b) % alignof(Big) == 0);
    }
}

TEST_CASE("small_vector — N=0 always allocates on heap", "[common][small_vector]") {
    small_vector<int, 0> v;
    CHECK(v.capacity() == 0);
    v.push_back(42);
    CHECK(v.size() == 1);
    CHECK_FALSE(v.is_small());
    CHECK(v[0] == 42);
}

// Regression: emplace_back with an argument that references an existing
// element must remain valid even when the call triggers reallocation. If the
// implementation freed the old buffer before constructing the new element, the
// forwarded reference would dangle and the resulting value would be garbage.
TEST_CASE("small_vector — emplace_back accepts self-referencing argument across growth",
          "[common][small_vector][regression]") {
    SECTION("inline -> heap transition") {
        small_vector<int, 2> v;
        v.push_back(11);
        v.push_back(22);
        REQUIRE(v.is_small());
        REQUIRE(v.size() == v.capacity());
        v.emplace_back(v[0]); // would dangle if the old buffer were freed first
        REQUIRE(v.size() == 3);
        CHECK_FALSE(v.is_small());
        CHECK(v[2] == 11);
    }

    SECTION("heap -> heap regrowth") {
        small_vector<int, 1> v;
        for (int i = 0; i < 8; ++i) {
            v.push_back(i);
        }
        REQUIRE(!v.is_small());
        // Fill to capacity, then self-reference push to force regrowth.
        while (v.size() < v.capacity()) {
            v.push_back(static_cast<int>(v.size()));
        }
        REQUIRE(v.size() == v.capacity());
        const int original_front = v.front();
        v.emplace_back(v.front());
        CHECK(v.back() == original_front);
    }

    SECTION("non-trivial type with self-reference") {
        small_vector<std::string, 2> v;
        v.emplace_back("alpha");
        v.emplace_back("beta");
        REQUIRE(v.size() == v.capacity());
        v.emplace_back(v[1]); // copy-construct from existing element across reallocation
        REQUIRE(v.size() == 3);
        CHECK(v[2] == "beta");
        // The original v[1] should still be intact in the (relocated) buffer.
        CHECK(v[1] == "beta");
    }
}

// Regression: an unreasonably large capacity request must not silently overflow
// `sizeof(T) * new_capacity` and allocate a too-small buffer. The container
// reports the failure as std::bad_alloc.
TEST_CASE("small_vector — reserve rejects sizes that would overflow byte count", "[common][small_vector][regression]") {
    // Pick a T that's larger than 1 byte so multiplication can overflow at sizes
    // well below numeric_limits<size_t>::max().
    struct Wide {
        std::uint64_t a, b, c, d; // 32 bytes
    };
    small_vector<Wide, 2> v;
    const auto max_count = std::numeric_limits<std::size_t>::max() / sizeof(Wide);
    CHECK_THROWS_AS(v.reserve(max_count + 1), std::bad_alloc);
    // The container must still be usable after a rejected reserve.
    CHECK(v.empty());
    v.push_back(Wide{1, 2, 3, 4});
    CHECK(v.size() == 1);
    CHECK(v[0].a == 1);
}

namespace {

struct SmallVectorElement {
    int key = 0;
    constexpr bool operator==(const SmallVectorElement& other) const noexcept {
        return key == other.key;
    }
};

struct HolderWithSmallVector {
    small_vector<SmallVectorElement, 4> elements;
};

} // namespace

namespace std {

template<>
struct equal_to<HolderWithSmallVector> {
    constexpr bool operator()(const HolderWithSmallVector& lhs, const HolderWithSmallVector& rhs) const noexcept {
        return lhs.elements == rhs.elements;
    }
};

} // namespace std

TEST_CASE("small_vector — operator== usable from a std::equal_to specialization", "[common][small_vector]") {
    HolderWithSmallVector lhs;
    HolderWithSmallVector rhs;
    CHECK(lhs.elements == rhs.elements);
    CHECK(std::equal_to<HolderWithSmallVector>{}(lhs, rhs));

    rhs.elements.push_back(SmallVectorElement{7});
    CHECK_FALSE(lhs.elements == rhs.elements);
    CHECK_FALSE(std::equal_to<HolderWithSmallVector>{}(lhs, rhs));
}
