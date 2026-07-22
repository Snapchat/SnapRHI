//
//  InplaceVectorTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::common::inplace_vector — fixed-capacity inline storage,
//  construction, modifiers, capacity-overflow exception paths, copy/move
//  semantics, iterator semantics, equality, and three-way comparison.
//  Includes a Capacity = 0 smoke test that validates the degenerate
//  zero-capacity case for both trivial and non-trivial element types.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/common/inplace_vector.h"

#include "TestHarness/Tracker.h"

#include <algorithm>
#include <array>
#include <catch2/catch.hpp>
#include <cstdint>
#include <initializer_list>
#include <list>
#include <memory>
#include <numeric>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <utility>
#include <vector>

using snap::rhi::common::inplace_vector;
using test_harness::Tracker;

namespace {

// Element type for typed-storage / constexpr tests. Intentionally local to this file so
// inplace_vector tests do not depend on RHI CreateInfo types whose traits may change
// for unrelated API reasons.
struct ConstexprTableElement {
    int field = 0;
};

static_assert(std::is_trivially_destructible_v<ConstexprTableElement>);
static_assert(std::is_default_constructible_v<ConstexprTableElement>);
static_assert(std::is_trivially_copyable_v<ConstexprTableElement>);

// Minimal aggregate embedding inplace_vector, mirroring compile-time CreateInfo tables.
struct ConstexprTableStub {
    inplace_vector<ConstexprTableElement, 4> elements{};
    int tag = 0;
};

// Standard-layout and trivially destructible, but default construction may throw — raw storage only.
struct ThrowOnDefaultConstruct {
    int value = 0;
    ThrowOnDefaultConstruct() noexcept(false) {
        throw std::runtime_error("ThrowOnDefaultConstruct");
    }
};

// Like a CreateInfo POD, but copy construction may throw — raw storage only (typed path needs nothrow copy).
struct ThrowOnCopyConstruct {
    int value = 0;
    ThrowOnCopyConstruct() noexcept = default;
    ThrowOnCopyConstruct(const ThrowOnCopyConstruct& other) noexcept(false) : value(other.value) {
        throw std::runtime_error("ThrowOnCopyConstruct");
    }
    ThrowOnCopyConstruct(ThrowOnCopyConstruct&&) noexcept = default;
    ThrowOnCopyConstruct& operator=(const ThrowOnCopyConstruct&) = default;
    ThrowOnCopyConstruct& operator=(ThrowOnCopyConstruct&&) noexcept = default;
};

struct ThrowOnSecondCopy {
    static inline int liveCount = 0;
    static inline int copyCount = 0;

    int value = 0;

    explicit ThrowOnSecondCopy(int value = 0) : value(value) {
        ++liveCount;
    }
    ThrowOnSecondCopy(const ThrowOnSecondCopy& other) : value(other.value) {
        if (++copyCount == 2) {
            throw std::runtime_error("ThrowOnSecondCopy");
        }
        ++liveCount;
    }
    ThrowOnSecondCopy(ThrowOnSecondCopy&& other) noexcept : value(other.value) {
        ++liveCount;
    }
    ~ThrowOnSecondCopy() {
        --liveCount;
    }
};

} // namespace

// ============================================================================
// Construction
// ============================================================================

TEST_CASE("inplace_vector — default construction is empty", "[common][inplace_vector]") {
    inplace_vector<int, 4> v;
    CHECK(v.empty());
    CHECK_FALSE(v.full());
    CHECK(v.size() == 0);
    CHECK(v.capacity() == 4);
    CHECK(v.max_size() == 4);
    CHECK(v.begin() == v.end());
}

TEST_CASE("inplace_vector — initializer_list constructor populates elements", "[common][inplace_vector]") {
    SECTION("partial fill") {
        inplace_vector<int, 4> v{1, 2, 3};
        REQUIRE(v.size() == 3);
        CHECK_FALSE(v.full());
        CHECK(v[0] == 1);
        CHECK(v[1] == 2);
        CHECK(v[2] == 3);
    }

    SECTION("exact capacity") {
        inplace_vector<int, 3> v{1, 2, 3};
        CHECK(v.size() == 3);
        CHECK(v.full());
    }

    SECTION("exceeding capacity throws std::length_error") {
        CHECK_THROWS_AS((inplace_vector<int, 2>{1, 2, 3}), std::length_error);
    }
}

TEST_CASE("inplace_vector — iterator-pair constructor with random-access iterator", "[common][inplace_vector]") {
    SECTION("fits within capacity") {
        std::vector<int> src{10, 20, 30};
        inplace_vector<int, 4> v(src.begin(), src.end());
        REQUIRE(v.size() == 3);
        CHECK(std::equal(v.begin(), v.end(), src.begin()));
    }

    SECTION("size > capacity throws via the random-access upfront check") {
        // The random-access fast-path computes std::distance and throws before
        // constructing any elements — so the container never enters a partially
        // populated state.
        std::vector<int> src{1, 2, 3, 4, 5};
        CHECK_THROWS_AS((inplace_vector<int, 2>(src.begin(), src.end())), std::length_error);
    }
}

TEST_CASE("inplace_vector — iterator-pair constructor with non-random-access iterator", "[common][inplace_vector]") {
    // std::list iterators are bidirectional but NOT random-access, so the
    // constructor falls through to the streaming overflow check at each step.
    SECTION("fits within capacity") {
        std::list<int> src{10, 20, 30};
        inplace_vector<int, 4> v(src.begin(), src.end());
        REQUIRE(v.size() == 3);
        CHECK(std::equal(v.begin(), v.end(), src.begin()));
    }

    SECTION("overflow during streaming throws and destroys partial elements") {
        Tracker::resetCounters();
        std::list<Tracker> src;
        src.emplace_back(1);
        src.emplace_back(2);
        src.emplace_back(3);
        const int srcLive = Tracker::liveCount;
        REQUIRE(srcLive == 3);

        // Capacity 2, source has 3 — overflow on the 3rd element. The partially
        // constructed inplace_vector must clean up its 2 already-constructed
        // elements before the throw propagates.
        CHECK_THROWS_AS((inplace_vector<Tracker, 2>(src.begin(), src.end())), std::length_error);
        // Source list still owns its 3 elements; no leaked Trackers from the
        // partial inplace_vector.
        CHECK(Tracker::liveCount == srcLive);
    }
}

// ============================================================================
// Copy / move semantics
// ============================================================================

TEST_CASE("inplace_vector — copy construction copies elements", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 4> src;
        src.emplace_back(1);
        src.emplace_back(2);
        src.emplace_back(3);
        REQUIRE(Tracker::liveCount == 3);

        const int copiesBefore = Tracker::copyCount;
        inplace_vector<Tracker, 4> dst = src;
        CHECK(Tracker::copyCount == copiesBefore + 3);
        REQUIRE(dst.size() == 3);
        CHECK(Tracker::liveCount == 6); // src + dst

        CHECK(dst[0].value == 1);
        CHECK(dst[1].value == 2);
        CHECK(dst[2].value == 3);

        // Mutating dst must not affect src.
        dst[0].value = 99;
        CHECK(src[0].value == 1);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("inplace_vector — failed copy construction destroys partial elements", "[common][inplace_vector]") {
    ThrowOnSecondCopy::liveCount = 0;
    ThrowOnSecondCopy::copyCount = 0;
    {
        inplace_vector<ThrowOnSecondCopy, 4> source;
        source.emplace_back(1);
        source.emplace_back(2);
        source.emplace_back(3);
        REQUIRE(ThrowOnSecondCopy::liveCount == 3);

        CHECK_THROWS_AS((inplace_vector<ThrowOnSecondCopy, 4>{source}), std::runtime_error);
        CHECK(ThrowOnSecondCopy::liveCount == 3);
    }
    CHECK(ThrowOnSecondCopy::liveCount == 0);
}

TEST_CASE("inplace_vector — copy assignment overwrites and is self-safe", "[common][inplace_vector]") {
    inplace_vector<int, 4> a{1, 2, 3, 4};
    inplace_vector<int, 4> b{9, 9};

    b = a;
    REQUIRE(b.size() == 4);
    CHECK(std::equal(b.begin(), b.end(), a.begin()));

    // Self-assignment must be a no-op.
    a = a;
    REQUIRE(a.size() == 4);
    CHECK(a[0] == 1);
    CHECK(a[3] == 4);
}

TEST_CASE("inplace_vector — move construction empties the source", "[common][inplace_vector]") {
    SECTION("non-trivial element type") {
        Tracker::resetCounters();
        {
            inplace_vector<Tracker, 4> src;
            src.emplace_back(10);
            src.emplace_back(20);
            REQUIRE(Tracker::liveCount == 2);

            inplace_vector<Tracker, 4> dst = std::move(src);
            CHECK(dst.size() == 2);
            CHECK(dst[0].value == 10);
            CHECK(dst[1].value == 20);

            // Source is left explicitly empty (the move ctor calls
            // other.clear() after the per-element move).
            CHECK(src.size() == 0);
            CHECK(src.empty());

            // Each source element was move-constructed into dst exactly once
            // and the now moved-from source slots were destroyed by clear().
            CHECK(Tracker::moveCount == 2);
            CHECK(Tracker::liveCount == 2);
        }
        CHECK(Tracker::liveCount == 0);
    }

    SECTION("move-only element type (unique_ptr)") {
        inplace_vector<std::unique_ptr<int>, 3> src;
        src.push_back(std::make_unique<int>(1));
        src.push_back(std::make_unique<int>(2));

        inplace_vector<std::unique_ptr<int>, 3> dst = std::move(src);
        REQUIRE(dst.size() == 2);
        CHECK(*dst[0] == 1);
        CHECK(*dst[1] == 2);
        CHECK(src.empty());
    }
}

TEST_CASE("inplace_vector — move assignment releases existing storage", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 4> dst;
        for (int i = 0; i < 3; ++i) {
            dst.emplace_back(i);
        }
        inplace_vector<Tracker, 4> src;
        src.emplace_back(100);
        src.emplace_back(200);
        REQUIRE(Tracker::liveCount == 5);

        dst = std::move(src);

        CHECK(dst.size() == 2);
        CHECK(dst[0].value == 100);
        CHECK(dst[1].value == 200);
        CHECK(src.empty());
        // dst's old 3 + src's old 2 are gone; only the 2 moved elements remain.
        CHECK(Tracker::liveCount == 2);

        // Self-assignment must be a no-op.
        dst = std::move(dst);
        CHECK(dst.size() == 2);
        CHECK(dst[0].value == 100);
    }
    CHECK(Tracker::liveCount == 0);
}

// ============================================================================
// Element access
// ============================================================================

TEST_CASE("inplace_vector — at() bounds-checks and throws", "[common][inplace_vector]") {
    inplace_vector<int, 4> v{1, 2, 3};
    CHECK(v.at(0) == 1);
    CHECK(v.at(2) == 3);
    CHECK_THROWS_AS(v.at(3), std::out_of_range);
    CHECK_THROWS_AS(v.at(99), std::out_of_range);

    const auto& cv = v;
    CHECK(cv.at(1) == 2);
    CHECK_THROWS_AS(cv.at(5), std::out_of_range);
}

TEST_CASE("inplace_vector — raw storage empty data() uses storage slot, not laundered T*", "[common][inplace_vector]") {
    inplace_vector<Tracker, 4> v;
    REQUIRE(v.empty());
    // Non-laundered slot address (Capacity > 0): valid for [begin, end) with begin == end.
    CHECK(v.data() != nullptr);
    CHECK(v.begin() == v.end());
    CHECK(v.begin() == v.data());
    CHECK(v.cbegin() == v.cend());
    CHECK(v.cbegin() == v.data());

    const auto& cv = v;
    CHECK(cv.data() != nullptr);

    v.emplace_back(1);
    REQUIRE(v.size() == 1);
    CHECK(v.data() == &v.front());

    v.clear();
    CHECK(v.empty());
    CHECK(v.data() != nullptr);
    CHECK(v.begin() == v.end());
}

TEST_CASE("inplace_vector — front, back and data refer to the live range", "[common][inplace_vector]") {
    inplace_vector<int, 4> v{10, 20, 30};
    CHECK(v.front() == 10);
    CHECK(v.back() == 30);
    CHECK(v.data()[1] == 20);
    CHECK(v.data() == &v[0]);

    v.front() = 99;
    CHECK(v[0] == 99);

    const auto& cv = v;
    CHECK(cv.front() == 99);
    CHECK(cv.back() == 30);
    CHECK(cv.data() == &cv[0]);
}

// ============================================================================
// Iterators
// ============================================================================

TEST_CASE("inplace_vector — iteration in both directions", "[common][inplace_vector]") {
    inplace_vector<int, 5> v{1, 2, 3, 4};

    int sum = std::accumulate(v.begin(), v.end(), 0);
    CHECK(sum == 10);

    int csum = std::accumulate(v.cbegin(), v.cend(), 0);
    CHECK(csum == 10);

    std::vector<int> reversed(v.rbegin(), v.rend());
    REQUIRE(reversed.size() == 4);
    CHECK(reversed[0] == 4);
    CHECK(reversed[3] == 1);

    // Range-based for picks up the iterator pair.
    int product = 1;
    for (int x : v) {
        product *= x;
    }
    CHECK(product == 24);
}

// ============================================================================
// Modifiers
// ============================================================================

TEST_CASE("inplace_vector — push_back stores elements until capacity", "[common][inplace_vector]") {
    inplace_vector<int, 3> v;
    v.push_back(1);
    v.push_back(2);
    v.push_back(3);
    REQUIRE(v.size() == 3);
    CHECK(v.full());
    CHECK(v[0] == 1);
    CHECK(v[2] == 3);
}

TEST_CASE("inplace_vector — push_back beyond capacity throws std::length_error", "[common][inplace_vector]") {
    inplace_vector<int, 2> v{1, 2};
    REQUIRE(v.full());
    CHECK_THROWS_AS(v.push_back(3), std::length_error);
    // State after the throw is unchanged.
    CHECK(v.size() == 2);
    CHECK(v[0] == 1);
    CHECK(v[1] == 2);

    // The rvalue overload must also throw.
    int value = 5;
    CHECK_THROWS_AS(v.push_back(std::move(value)), std::length_error);
    CHECK(v.size() == 2);
}

TEST_CASE("inplace_vector — emplace_back constructs in place and returns a reference", "[common][inplace_vector]") {
    inplace_vector<std::pair<int, std::string>, 2> v;
    auto& ref = v.emplace_back(7, std::string{"hello"});
    CHECK(ref.first == 7);
    CHECK(ref.second == "hello");
    CHECK(&ref == &v.back());
}

TEST_CASE("inplace_vector — emplace_back beyond capacity throws std::length_error", "[common][inplace_vector]") {
    inplace_vector<int, 1> v;
    v.emplace_back(1);
    CHECK_THROWS_AS(v.emplace_back(2), std::length_error);
    CHECK(v.size() == 1);
}

TEST_CASE("inplace_vector — pop_back destroys the last element", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 3> v;
        v.emplace_back(1);
        v.emplace_back(2);
        v.emplace_back(3);
        REQUIRE(Tracker::liveCount == 3);

        v.pop_back();
        CHECK(v.size() == 2);
        CHECK(v.back().value == 2);
        CHECK(Tracker::liveCount == 2);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("inplace_vector — clear destroys all elements but preserves capacity", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 4> v;
        v.emplace_back(1);
        v.emplace_back(2);
        v.emplace_back(3);
        REQUIRE(Tracker::liveCount == 3);

        v.clear();
        CHECK(v.empty());
        CHECK(v.size() == 0);
        CHECK(v.capacity() == 4); // capacity is a compile-time constant
        CHECK(Tracker::liveCount == 0);
    }
}

TEST_CASE("inplace_vector — destructor releases all elements", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 4> v;
        v.emplace_back(1);
        v.emplace_back(2);
        v.emplace_back(3);
        v.emplace_back(4);
        CHECK(Tracker::liveCount == 4);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("inplace_vector — resize grows and value-initializes new elements", "[common][inplace_vector]") {
    inplace_vector<int, 5> v{1, 2};
    v.resize(4);
    REQUIRE(v.size() == 4);
    CHECK(v[0] == 1);
    CHECK(v[1] == 2);
    CHECK(v[2] == 0);
    CHECK(v[3] == 0);
}

TEST_CASE("inplace_vector — resize shrinks and destroys excess elements", "[common][inplace_vector]") {
    Tracker::resetCounters();
    {
        inplace_vector<Tracker, 5> v;
        for (int i = 0; i < 5; ++i) {
            v.emplace_back(i);
        }
        REQUIRE(Tracker::liveCount == 5);

        v.resize(2);
        CHECK(v.size() == 2);
        CHECK(Tracker::liveCount == 2);
        CHECK(v[0].value == 0);
        CHECK(v[1].value == 1);
    }
    CHECK(Tracker::liveCount == 0);
}

TEST_CASE("inplace_vector — resize beyond capacity throws std::length_error", "[common][inplace_vector]") {
    inplace_vector<int, 3> v{1, 2};
    CHECK_THROWS_AS(v.resize(4), std::length_error);
    // Unchanged after the throw.
    CHECK(v.size() == 2);
    CHECK(v[0] == 1);
    CHECK(v[1] == 2);
}

// ============================================================================
// Comparison
// ============================================================================

TEST_CASE("inplace_vector — equality compares element-by-element", "[common][inplace_vector]") {
    inplace_vector<int, 4> a{1, 2, 3};
    inplace_vector<int, 4> b{1, 2, 3};
    inplace_vector<int, 4> c{1, 2, 4};
    inplace_vector<int, 4> d{1, 2};

    CHECK(a == b);
    CHECK_FALSE(a != b);
    CHECK(a != c);
    CHECK(a != d); // different size
}

TEST_CASE("inplace_vector — three-way comparison matches std::vector", "[common][inplace_vector]") {
    // Build matched pairs of inplace_vector / std::vector and confirm the
    // ordering relation agrees on every dimension (size, prefix, mismatch).
    auto check = [](std::initializer_list<int> lhsInit, std::initializer_list<int> rhsInit) {
        inplace_vector<int, 6> ivLhs(lhsInit);
        inplace_vector<int, 6> ivRhs(rhsInit);
        std::vector<int> vLhs(lhsInit);
        std::vector<int> vRhs(rhsInit);

        CHECK((ivLhs < ivRhs) == (vLhs < vRhs));
        CHECK((ivLhs <= ivRhs) == (vLhs <= vRhs));
        CHECK((ivLhs > ivRhs) == (vLhs > vRhs));
        CHECK((ivLhs >= ivRhs) == (vLhs >= vRhs));
        CHECK((ivLhs == ivRhs) == (vLhs == vRhs));
    };

    check({1, 2, 3}, {1, 2, 3}); // equal
    check({1, 2, 3}, {1, 2, 4}); // last element differs
    check({1, 2}, {1, 2, 3});    // prefix
    check({1, 2, 3}, {1, 2});    // reverse prefix
    check({}, {1});              // empty vs non-empty
    check({}, {});               // both empty
}

// ============================================================================
// Type properties
// ============================================================================

TEST_CASE("inplace_vector — type traits for trivial element types", "[common][inplace_vector]") {
    using IV = inplace_vector<int, 4>;

    STATIC_REQUIRE(std::is_nothrow_default_constructible_v<IV>);
    STATIC_REQUIRE(std::is_nothrow_move_constructible_v<IV>);
    STATIC_REQUIRE(std::is_copy_constructible_v<IV>);
    STATIC_REQUIRE(std::is_copy_assignable_v<IV>);
    STATIC_REQUIRE(std::is_move_assignable_v<IV>);

    // Trivial element types use a defaulted destructor so callers can embed
    // the container in compile-time tables and other literal-type contexts.
    STATIC_REQUIRE(std::is_trivially_destructible_v<IV>);
}

TEST_CASE("inplace_vector — type traits for non-trivial element types", "[common][inplace_vector]") {
    using IV = inplace_vector<Tracker, 4>;

    // Non-trivial T uses raw byte storage; the container destructor runs clear()
    // and is not trivially destructible.
    STATIC_REQUIRE_FALSE(std::is_trivially_destructible_v<IV>);
}

TEST_CASE("inplace_vector — throwing default construction selects raw storage", "[common][inplace_vector]") {
    STATIC_REQUIRE(!snap::rhi::common::detail::inplace_vector_uses_typed_storage_v<ThrowOnDefaultConstruct, 4>);

    inplace_vector<ThrowOnDefaultConstruct, 4> v;
    REQUIRE(v.empty());
    CHECK(v.data() != nullptr);
    CHECK(v.begin() == v.end());
}

TEST_CASE("inplace_vector — throwing copy construction selects raw storage", "[common][inplace_vector]") {
    STATIC_REQUIRE(!snap::rhi::common::detail::inplace_vector_uses_typed_storage_v<ThrowOnCopyConstruct, 4>);

    inplace_vector<ThrowOnCopyConstruct, 4> v;
    v.emplace_back();
    REQUIRE(v.size() == 1);

    ThrowOnCopyConstruct source;
    CHECK_THROWS_AS(v.push_back(source), std::runtime_error);

    ThrowOnCopyConstruct moved;
    REQUIRE_NOTHROW(v.push_back(std::move(moved)));
    CHECK(v.size() == 2);
}

TEST_CASE("inplace_vector — works with move-only element types", "[common][inplace_vector]") {
    inplace_vector<std::unique_ptr<int>, 3> v;
    v.push_back(std::make_unique<int>(1));
    v.push_back(std::make_unique<int>(2));
    v.push_back(std::make_unique<int>(3));
    REQUIRE(v.size() == 3);
    CHECK(*v[0] == 1);
    CHECK(*v[2] == 3);
}

TEST_CASE("inplace_vector — preserves alignment of over-aligned element types", "[common][inplace_vector]") {
    struct alignas(32) Big {
        int v;
    };
    inplace_vector<Big, 4> v;
    for (int i = 0; i < 4; ++i) {
        v.push_back(Big{i});
    }
    REQUIRE(v.size() == 4);
    for (const auto& b : v) {
        CHECK(reinterpret_cast<std::uintptr_t>(&b) % alignof(Big) == 0);
    }
}

// ============================================================================
// Capacity = 0 smoke test
// ============================================================================

// Smoke test for the degenerate Capacity = 0 case. Zero is a legitimate
// template argument: a capacity derived from a configurable bound (e.g.
// `MaxSubpasses * (MaxSubpasses - 1)`) can evaluate to zero for some
// configurations. Exercises both trivial and non-trivial element types to
// catch compile-time failures and broken query semantics for zero-sized
// inline storage.
TEMPLATE_TEST_CASE("inplace_vector — Capacity = 0 smoke test", "[common][inplace_vector]", int, std::string) {
    using IV = inplace_vector<TestType, 0>;

    SECTION("default-constructs into an empty, full, zero-capacity container") {
        IV v;
        CHECK(v.empty());
        CHECK(v.full()); // _size == Capacity == 0
        CHECK(v.size() == 0);
        CHECK(v.capacity() == 0);
        CHECK(v.max_size() == 0);
        CHECK(v.data() == nullptr);
        CHECK(v.begin() == v.end());
        CHECK(v.cbegin() == v.cend());
    }

    SECTION("empty initializer_list is accepted") {
        IV v{};
        CHECK(v.empty());
    }

    SECTION("empty iterator range is accepted") {
        std::vector<TestType> src;
        IV v(src.begin(), src.end());
        CHECK(v.empty());
    }

    SECTION("non-empty initializer_list throws std::length_error") {
        CHECK_THROWS_AS((IV{TestType{}}), std::length_error);
    }

    SECTION("push_back throws std::length_error immediately") {
        IV v;
        TestType element{};
        CHECK_THROWS_AS(v.push_back(element), std::length_error);
        CHECK_THROWS_AS(v.push_back(TestType{}), std::length_error);
        CHECK(v.empty());
    }

    SECTION("emplace_back throws std::length_error immediately") {
        IV v;
        CHECK_THROWS_AS(v.emplace_back(), std::length_error);
        CHECK(v.empty());
    }

    SECTION("resize(0) is a no-op and resize(>0) throws") {
        IV v;
        v.resize(0);
        CHECK(v.empty());
        CHECK_THROWS_AS(v.resize(1), std::length_error);
        CHECK(v.empty());
    }

    SECTION("at() always throws std::out_of_range") {
        IV v;
        CHECK_THROWS_AS(v.at(0), std::out_of_range);
        const auto& cv = v;
        CHECK_THROWS_AS(cv.at(0), std::out_of_range);
    }

    SECTION("copy and move of an empty zero-capacity container are no-ops") {
        IV a;
        IV b = a;
        CHECK(b.empty());
        IV c = std::move(a);
        CHECK(c.empty());
        CHECK(a.empty());
    }

    SECTION("two zero-capacity containers compare equal") {
        IV a;
        IV b;
        CHECK(a == b);
        CHECK_FALSE(a != b);
    }
}

// ============================================================================
// Literal type / constexpr initialization (CreateInfo compile-time tables)
// ============================================================================

TEST_CASE("inplace_vector — supports constexpr initialization for literal element types", "[common][inplace_vector]") {
    constexpr inplace_vector<int, 4> values = [] {
        inplace_vector<int, 4> result;
        result.resize(2);
        result[0] = 10;
        result[1] = 20;
        return result;
    }();

    STATIC_REQUIRE(values.size() == 2);
    STATIC_REQUIRE(values[0] == 10);
    STATIC_REQUIRE(values[1] == 20);

    constexpr inplace_vector<ConstexprTableElement, 4> elements = [] {
        inplace_vector<ConstexprTableElement, 4> result;
        result.resize(1);
        result[0].field = 2;
        return result;
    }();
    STATIC_REQUIRE(elements.size() == 1);
    STATIC_REQUIRE(elements[0].field == 2);
}

TEST_CASE("inplace_vector — supports constexpr initialization when embedded in an aggregate",
          "[common][inplace_vector]") {
    constexpr ConstexprTableStub table = [] {
        ConstexprTableStub result;
        result.tag = 42;
        result.elements.resize(1);
        result.elements[0].field = 7;
        return result;
    }();

    STATIC_REQUIRE(table.tag == 42);
    STATIC_REQUIRE(table.elements.size() == 1);
    STATIC_REQUIRE(table.elements[0].field == 7);
}
