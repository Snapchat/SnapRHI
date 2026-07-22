#include "snap/rhi/common/move_only_function.h"

#include <catch2/catch.hpp>

#include <type_traits>

namespace {
struct ThrowingCallable {
    void operator()() {}
};

struct NothrowCallable {
    void operator()() noexcept {}
};

struct RvalueCallable {
    bool* called = nullptr;

    void operator()() && noexcept {
        *called = true;
    }
};

struct LvalueCallable {
    void operator()() & noexcept {}
};
} // namespace

TEST_CASE("move_only_function enforces noexcept signatures", "[common][move-only-function]") {
    using Function = snap::rhi::common::move_only_function<void() noexcept>;

    STATIC_REQUIRE_FALSE(std::is_constructible_v<Function, ThrowingCallable>);
    STATIC_REQUIRE(std::is_constructible_v<Function, NothrowCallable>);

    bool called = false;
    Function function = [&called]() noexcept { called = true; };
    function();
    CHECK(called);

    function = nullptr;
    CHECK_FALSE(function);
}

TEST_CASE("move_only_function preserves rvalue call qualification", "[common][move-only-function]") {
    using UnqualifiedFunction = snap::rhi::common::move_only_function<void() noexcept>;
    using RvalueFunction = snap::rhi::common::move_only_function<void() && noexcept>;

    STATIC_REQUIRE(std::is_constructible_v<UnqualifiedFunction, LvalueCallable>);
    STATIC_REQUIRE_FALSE(std::is_constructible_v<UnqualifiedFunction, RvalueCallable>);
    STATIC_REQUIRE_FALSE(std::is_constructible_v<RvalueFunction, LvalueCallable>);
    STATIC_REQUIRE(std::is_constructible_v<RvalueFunction, RvalueCallable>);

    bool called = false;
    RvalueFunction function = RvalueCallable{&called};
    std::move(function)();
    CHECK(called);
}
