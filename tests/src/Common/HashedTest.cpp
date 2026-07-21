//
//  HashedTest.cpp
//  unitest-catch2
//
//  Tests for snap::rhi::common::hashed — implicit construction/conversion,
//  precomputed-hash semantics, equality, and std::hash specialization.
//  Copyright © 2026 Snapchat. All rights reserved.
//

#include "snap/rhi/common/hashed.h"

#include <catch2/catch.hpp>

#include <functional>
#include <string>
#include <type_traits>
#include <unordered_map>
#include <unordered_set>
#include <utility>

using snap::rhi::common::hashed;
using snap::rhi::common::hashed_unordered_map;

namespace {
// A hasher that counts how often it has been invoked — lets us prove the hash
// is computed exactly once at construction, not on every query.
struct CountingHash {
    static int& counter() {
        static int c = 0;
        return c;
    }

    std::size_t operator()(int value) const noexcept {
        ++counter();
        return std::hash<int>{}(value);
    }
};
} // namespace

TEST_CASE("hashed — implicit construction from value", "[common][hashed]") {
    SECTION("from int") {
        hashed<int> h = 42;
        REQUIRE(h.get() == 42);
    }

    SECTION("from std::string (copy)") {
        std::string source = "hello";
        hashed<std::string> h = source;
        REQUIRE(h.get() == "hello");
        REQUIRE(source == "hello"); // untouched
    }

    SECTION("from std::string (move)") {
        std::string source = "movable";
        hashed<std::string> h = std::move(source);
        REQUIRE(h.get() == "movable");
    }
}

TEST_CASE("hashed — implicit conversion to const T&", "[common][hashed]") {
    auto sumOfInts = [](const int& a, const int& b) { return a + b; };

    hashed<int> a = 10;
    hashed<int> b = 32;

    // Implicit conversion at call site.
    REQUIRE(sumOfInts(a, b) == 42);

    SECTION("conversion yields a reference to the stored value") {
        hashed<std::string> h = std::string("abc");
        const std::string& ref = h;
        REQUIRE(&ref == &h.get());
    }
}

TEST_CASE("hashed — hash() matches std::hash<T> and is precomputed", "[common][hashed]") {
    SECTION("operator() agrees with hash()") {
        hashed<int> h = 99;
        REQUIRE(h() == h.hash());
        REQUIRE(h() == std::hash<int>{}(99));
    }

    SECTION("hash() agrees with default std::hash<T>") {
        hashed<int> h = 12345;
        REQUIRE(h.hash() == std::hash<int>{}(12345));

        hashed<std::string> hs = std::string("snap");
        REQUIRE(hs.hash() == std::hash<std::string>{}(std::string("snap")));
    }

    SECTION("hasher is invoked exactly once at construction") {
        CountingHash::counter() = 0;

        hashed<int, CountingHash> h = 7;
        REQUIRE(CountingHash::counter() == 1);

        // Multiple queries must not re-invoke the hasher.
        (void)h.hash();
        (void)h.hash();
        (void)h.get();
        REQUIRE(CountingHash::counter() == 1);
    }

    SECTION("std::hash<hashed<T>> returns the precomputed value") {
        CountingHash::counter() = 0;

        hashed<int, CountingHash> h = 99;
        REQUIRE(CountingHash::counter() == 1);

        std::hash<hashed<int, CountingHash>> stdHasher;
        REQUIRE(stdHasher(h) == h.hash());
        REQUIRE(stdHasher(h) == h.hash());
        // Still exactly one underlying hash computation — std::hash<hashed<...>>
        // just reads the cached value.
        REQUIRE(CountingHash::counter() == 1);
    }
}

TEST_CASE("hashed — equality", "[common][hashed]") {
    hashed<int> a = 5;
    hashed<int> b = 5;
    hashed<int> c = 6;

    REQUIRE(a == b);
    REQUIRE_FALSE(a != b);
    REQUIRE(a != c);
    REQUIRE_FALSE(a == c);
}

TEST_CASE("hashed — heterogeneous comparison with raw T", "[common][hashed]") {
    // Verifies the dual implicit conversions (T -> hashed and hashed -> const T&)
    // don't make `h == value` ambiguous.
    SECTION("int") {
        hashed<int> h = 42;
        REQUIRE(h == 42);
        REQUIRE(42 == h);
        REQUIRE_FALSE(h == 7);
        REQUIRE_FALSE(7 == h);
        REQUIRE(h != 7);
        REQUIRE(7 != h);
    }

    SECTION("std::string") {
        hashed<std::string> h = std::string("snap");
        REQUIRE(h == std::string("snap"));
        REQUIRE(std::string("snap") == h);
        REQUIRE(h != std::string("chat"));
    }
}

TEST_CASE("hashed — rvalue accessors are deleted (no silent dangling ref)", "[common][hashed]") {
    // Regression: binding `const T& x = rvalue_hashed` would otherwise pick the
    // lvalue conversion via `const &` reference-binding rules and leave x as a
    // dangling reference into the destroyed wrapper. The rvalue overloads are
    // `= delete`d to turn that mistake into a compile error.
    using H = hashed<std::string>;

    STATIC_REQUIRE(std::is_convertible_v<const H&, const std::string&>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<H&&, const std::string&>);
    STATIC_REQUIRE_FALSE(std::is_convertible_v<const H&&, const std::string&>);

    SECTION("lvalue path still works and returns a reference into the wrapper") {
        hashed<std::string> h = std::string("lvalue-stored");
        const std::string& ref = h.get();
        REQUIRE(&ref == &static_cast<const std::string&>(h));
    }
}

TEST_CASE("hashed — copy and move preserve cached hash", "[common][hashed]") {
    SECTION("copy") {
        hashed<int, CountingHash> source = 21;
        CountingHash::counter() = 0;

        hashed<int, CountingHash> copy = source;
        REQUIRE(copy.get() == 21);
        REQUIRE(copy.hash() == source.hash());
        // Copy must not re-hash.
        REQUIRE(CountingHash::counter() == 0);
    }

    SECTION("move") {
        hashed<std::string> source = std::string("snapchat");
        const std::size_t expectedHash = source.hash();

        hashed<std::string> moved = std::move(source);
        REQUIRE(moved.get() == "snapchat");
        REQUIRE(moved.hash() == expectedHash);
    }
}

TEST_CASE("hashed — works as key in unordered containers", "[common][hashed]") {
    SECTION("unordered_set") {
        std::unordered_set<hashed<int>> set;
        set.insert(1);
        set.insert(2);
        set.insert(2); // duplicate
        set.insert(3);

        REQUIRE(set.size() == 3);
        REQUIRE(set.count(hashed<int>{2}) == 1);
        REQUIRE(set.count(hashed<int>{42}) == 0);
    }

    SECTION("unordered_map") {
        std::unordered_map<hashed<std::string>, int> map;
        map.emplace(std::string("alpha"), 1);
        map.emplace(std::string("beta"), 2);

        REQUIRE(map.at(hashed<std::string>{std::string("alpha")}) == 1);
        REQUIRE(map.at(hashed<std::string>{std::string("beta")}) == 2);
    }

    SECTION("hashed_unordered_map heterogeneous lookup") {
        hashed_unordered_map<std::string, int> map;
        const std::string alpha = "alpha";
        map.emplace(alpha, 1);

        const auto itr = map.find(alpha);
        REQUIRE(itr != map.end());
        REQUIRE(itr->second == 1);
    }
}
