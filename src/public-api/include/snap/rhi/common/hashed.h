#pragma once

#include <cstddef>
#include <functional>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace snap::rhi::common {
/**
 * @brief Wraps a value of type T together with its precomputed hash.
 *
 * Use snap::rhi::common::hashed<T> instead of T directly when the same value
 * participates in many hash lookups: the hash is computed exactly once (at
 * construction) and reused on every subsequent query.
 *
 * The wrapper is implicitly constructible from T and implicitly convertible
 * to const T&, so it can be dropped in transparently where a read-only T is
 * expected. Use get() when an explicit accessor is preferred.
 *
 * A transparent std::hash specialization is provided so hashed<T> can be used directly
 * as a key in unordered associative containers.
 */
template<typename T, typename Hasher = std::hash<T>>
class hashed {
public:
    using value_type = T;
    using hasher_type = Hasher;

    // =========================================================================
    // Constructors
    // =========================================================================

    // Implicit construction from T (copy)
    constexpr hashed(const T& value) : _value(value), _hash(Hasher{}(_value)) {}

    // Implicit construction from T (move)
    constexpr hashed(T&& value) : _value(std::move(value)), _hash(Hasher{}(_value)) {}

    constexpr hashed(const hashed&) = default;
    constexpr hashed(hashed&&) = default;
    constexpr hashed& operator=(const hashed&) = default;
    constexpr hashed& operator=(hashed&&) = default;

    // =========================================================================
    // Accessors
    // =========================================================================

    // Implicit conversion to const T& on lvalues.
    constexpr operator const T&() const& noexcept {
        return _value;
    }

    // Deleting the rvalue overload makes `const T& x = makeHashed()` a compile
    // error instead of a silent dangling reference. Store the wrapper in a
    // named variable before taking a reference into it.
    constexpr operator const T&() const&& = delete;

    [[nodiscard]] constexpr const T& get() const& noexcept {
        return _value;
    }

    [[nodiscard]] constexpr const T& get() const&& = delete;

    [[nodiscard]] constexpr std::size_t hash() const noexcept {
        return _hash;
    }

    [[nodiscard]] constexpr std::size_t operator()() const noexcept {
        return _hash;
    }

    // =========================================================================
    // Comparison
    // =========================================================================

    friend constexpr bool operator==(const hashed& lhs, const hashed& rhs) noexcept(
        noexcept(std::equal_to<T>{}(std::declval<const T&>(), std::declval<const T&>()))) {
        // Fast reject via hash; fall back to value equality on collision.
        return lhs._hash == rhs._hash && std::equal_to<T>{}(lhs._value, rhs._value);
    }

    friend constexpr bool operator!=(const hashed& lhs, const hashed& rhs) noexcept(noexcept(lhs == rhs)) {
        return !(lhs == rhs);
    }

    // Heterogeneous comparison with raw T. Without this overload, `h == value`
    // is ambiguous because both implicit directions (T -> hashed and
    // hashed -> const T&) are viable. C++20 reversed-candidate lookup makes
    // `value == h` work via this same overload.
    friend constexpr bool operator==(const hashed& lhs,
                                     const T& rhs) noexcept(noexcept(std::equal_to<T>{}(std::declval<const T&>(),
                                                                                        std::declval<const T&>()))) {
        return std::equal_to<T>{}(lhs._value, rhs);
    }

private:
    T _value;
    std::size_t _hash;
};
} // namespace snap::rhi::common

namespace std {
template<typename T, typename Hasher>
struct hash<snap::rhi::common::hashed<T, Hasher>> {
    using is_transparent = void;

    constexpr std::size_t operator()(const snap::rhi::common::hashed<T, Hasher>& value) const noexcept {
        return value();
    }

    constexpr std::size_t operator()(const T& value) const noexcept(noexcept(Hasher{}(value))) {
        return Hasher{}(value);
    }
};
} // namespace std

namespace snap::rhi::common {
template<typename T, typename V, typename Hasher = std::hash<T>, typename KeyEqual = std::equal_to<>>
using hashed_unordered_map = std::unordered_map<hashed<T, Hasher>, V, std::hash<hashed<T, Hasher>>, KeyEqual>;

template<typename T, typename Hasher = std::hash<T>, typename KeyEqual = std::equal_to<>>
using hashed_unordered_set = std::unordered_set<hashed<T, Hasher>, std::hash<hashed<T, Hasher>>, KeyEqual>;
} // namespace snap::rhi::common
