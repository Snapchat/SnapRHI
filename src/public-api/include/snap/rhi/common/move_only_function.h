#pragma once

#include <cassert>
#include <functional>
#include <memory>
#include <new>
#include <type_traits>
#include <utility>

namespace snap::rhi::common {

// Configuration for Small Buffer Optimization
constexpr std::size_t SBO_SIZE = sizeof(void*) * 3;
constexpr std::size_t SBO_ALIGN = alignof(void*);

template<typename Signature>
class move_only_function;

// Macro to generate specializations for cv/ref/noexcept qualifiers.
#define GENERATE_MOF_SPECIALIZATION(CONST_QUAL, REF_QUAL, NOEXCEPT_QUAL, IS_NOEXCEPT, IS_RVALUE)                       \
    template<typename R, typename... Args>                                                                             \
    class move_only_function<R(Args...) CONST_QUAL REF_QUAL NOEXCEPT_QUAL> {                                           \
    public:                                                                                                            \
        using result_type = R;                                                                                         \
                                                                                                                       \
        move_only_function() noexcept = default;                                                                       \
        move_only_function(std::nullptr_t) noexcept {}                                                                 \
                                                                                                                       \
        move_only_function(move_only_function&& other) noexcept {                                                      \
            move_from(std::move(other));                                                                               \
        }                                                                                                              \
                                                                                                                       \
        move_only_function& operator=(move_only_function&& other) noexcept {                                           \
            if (this != &other) {                                                                                      \
                reset();                                                                                               \
                move_from(std::move(other));                                                                           \
            }                                                                                                          \
            return *this;                                                                                              \
        }                                                                                                              \
                                                                                                                       \
        move_only_function(const move_only_function&) = delete;                                                        \
        move_only_function& operator=(const move_only_function&) = delete;                                             \
                                                                                                                       \
        ~move_only_function() noexcept {                                                                               \
            reset();                                                                                                   \
        }                                                                                                              \
                                                                                                                       \
        move_only_function& operator=(std::nullptr_t) noexcept {                                                       \
            reset();                                                                                                   \
            return *this;                                                                                              \
        }                                                                                                              \
                                                                                                                       \
        template<typename F,                                                                                           \
                 typename DecayF = std::decay_t<F>,                                                                    \
                 typename InvokeF = std::conditional_t<IS_RVALUE, DecayF CONST_QUAL&&, DecayF CONST_QUAL&>,            \
                 typename = std::enable_if_t<!std::is_same_v<DecayF, move_only_function> &&                            \
                                             std::is_invocable_r_v<R, InvokeF, Args...> &&                             \
                                             (!IS_NOEXCEPT || std::is_nothrow_invocable_r_v<R, InvokeF, Args...>)>>    \
        move_only_function(F&& f) {                                                                                    \
            if constexpr (std::is_pointer_v<DecayF> || std::is_member_pointer_v<DecayF>) {                             \
                if (f == nullptr)                                                                                      \
                    return;                                                                                            \
            }                                                                                                          \
            initialize(std::forward<F>(f));                                                                            \
        }                                                                                                              \
                                                                                                                       \
        template<typename F,                                                                                           \
                 typename DecayF = std::decay_t<F>,                                                                    \
                 typename InvokeF = std::conditional_t<IS_RVALUE, DecayF CONST_QUAL&&, DecayF CONST_QUAL&>,            \
                 typename = std::enable_if_t<!std::is_same_v<DecayF, move_only_function> &&                            \
                                             std::is_invocable_r_v<R, InvokeF, Args...> &&                             \
                                             (!IS_NOEXCEPT || std::is_nothrow_invocable_r_v<R, InvokeF, Args...>)>>    \
        move_only_function& operator=(F&& f) {                                                                         \
            move_only_function(std::forward<F>(f)).swap(*this);                                                        \
            return *this;                                                                                              \
        }                                                                                                              \
                                                                                                                       \
        R operator()(Args... args) CONST_QUAL REF_QUAL NOEXCEPT_QUAL {                                                 \
            assert(vtable_ && "Invoking empty move_only_function");                                                    \
            return vtable_->invoke(const_cast<std::byte*>(&storage_[0]), std::forward<Args>(args)...);                 \
        }                                                                                                              \
                                                                                                                       \
        explicit operator bool() const noexcept {                                                                      \
            return vtable_ != nullptr;                                                                                 \
        }                                                                                                              \
                                                                                                                       \
        void swap(move_only_function& other) noexcept {                                                                \
            if (this == &other)                                                                                        \
                return;                                                                                                \
            /* Relocate through the vtable's move op so non-trivially-relocatable SBO callables */                     \
            /* have their move ctors/dtors run, rather than blindly byte-swapping storage. */                          \
            move_only_function tmp(std::move(other));                                                                  \
            other = std::move(*this);                                                                                  \
            *this = std::move(tmp);                                                                                    \
        }                                                                                                              \
                                                                                                                       \
    private:                                                                                                           \
        struct VTable {                                                                                                \
            void (*destroy)(std::byte*) noexcept;                                                                      \
            void (*move)(std::byte * dst, std::byte* src) noexcept;                                                    \
            R (*invoke)(std::byte*, Args&&...) NOEXCEPT_QUAL;                                                          \
        };                                                                                                             \
                                                                                                                       \
        const VTable* vtable_ = nullptr;                                                                               \
        alignas(SBO_ALIGN) std::byte storage_[SBO_SIZE];                                                               \
                                                                                                                       \
        /* Check SBO */                                                                                                \
        template<typename T>                                                                                           \
        static constexpr bool fits_in_sbo =                                                                            \
            sizeof(T) <= SBO_SIZE && alignof(T) <= SBO_ALIGN && std::is_nothrow_move_constructible_v<T>;               \
                                                                                                                       \
        /* Operations implementations */                                                                               \
        template<typename T>                                                                                           \
        static void destroy_impl(std::byte* ptr) noexcept {                                                            \
            if constexpr (fits_in_sbo<T>) {                                                                            \
                reinterpret_cast<T*>(ptr)->~T();                                                                       \
            } else {                                                                                                   \
                delete *reinterpret_cast<T**>(ptr);                                                                    \
            }                                                                                                          \
        }                                                                                                              \
                                                                                                                       \
        template<typename T>                                                                                           \
        static void move_impl(std::byte* dst, std::byte* src) noexcept {                                               \
            if constexpr (fits_in_sbo<T>) {                                                                            \
                new (dst) T(std::move(*reinterpret_cast<T*>(src)));                                                    \
                reinterpret_cast<T*>(src)->~T();                                                                       \
            } else {                                                                                                   \
                *reinterpret_cast<T**>(dst) = *reinterpret_cast<T**>(src);                                             \
                *reinterpret_cast<T**>(src) = nullptr;                                                                 \
            }                                                                                                          \
        }                                                                                                              \
                                                                                                                       \
        template<typename T>                                                                                           \
        static R invoke_impl(std::byte* ptr, Args&&... args) NOEXCEPT_QUAL {                                           \
            if constexpr (fits_in_sbo<T>) {                                                                            \
                auto& callable = *reinterpret_cast<T CONST_QUAL*>(ptr);                                                \
                if constexpr (IS_RVALUE) {                                                                             \
                    return std::invoke(std::move(callable), std::forward<Args>(args)...);                              \
                } else {                                                                                               \
                    return std::invoke(callable, std::forward<Args>(args)...);                                         \
                }                                                                                                      \
            } else {                                                                                                   \
                auto& callable = static_cast<T CONST_QUAL&>(**reinterpret_cast<T**>(ptr));                             \
                if constexpr (IS_RVALUE) {                                                                             \
                    return std::invoke(std::move(callable), std::forward<Args>(args)...);                              \
                } else {                                                                                               \
                    return std::invoke(callable, std::forward<Args>(args)...);                                         \
                }                                                                                                      \
            }                                                                                                          \
        }                                                                                                              \
                                                                                                                       \
        template<typename T>                                                                                           \
        void initialize(T&& f) {                                                                                       \
            using Decayed = std::decay_t<T>;                                                                           \
            if constexpr (fits_in_sbo<Decayed>) {                                                                      \
                new (&storage_[0]) Decayed(std::forward<T>(f));                                                        \
            } else {                                                                                                   \
                /* Use storage as a pointer holder */                                                                  \
                *reinterpret_cast<Decayed**>(&storage_[0]) = new Decayed(std::forward<T>(f));                          \
            }                                                                                                          \
            static constexpr VTable vt{destroy_impl<Decayed>, move_impl<Decayed>, invoke_impl<Decayed>};               \
            vtable_ = &vt;                                                                                             \
        }                                                                                                              \
                                                                                                                       \
        void reset() noexcept {                                                                                        \
            if (vtable_) {                                                                                             \
                vtable_->destroy(&storage_[0]);                                                                        \
                vtable_ = nullptr;                                                                                     \
            }                                                                                                          \
        }                                                                                                              \
                                                                                                                       \
        /* Relocate other's callable into *this (which must be empty), leaving other empty. */                         \
        void move_from(move_only_function&& other) noexcept {                                                          \
            if (other.vtable_) {                                                                                       \
                other.vtable_->move(&storage_[0], &other.storage_[0]);                                                 \
                vtable_ = other.vtable_;                                                                               \
                other.vtable_ = nullptr;                                                                               \
            }                                                                                                          \
        }                                                                                                              \
                                                                                                                       \
        friend void swap(move_only_function& lhs, move_only_function& rhs) noexcept {                                  \
            lhs.swap(rhs);                                                                                             \
        }                                                                                                              \
    };

// Generate specializations
GENERATE_MOF_SPECIALIZATION(, , , false, false)
GENERATE_MOF_SPECIALIZATION(const, , , false, false)
GENERATE_MOF_SPECIALIZATION(, , noexcept, true, false)
GENERATE_MOF_SPECIALIZATION(const, , noexcept, true, false)

GENERATE_MOF_SPECIALIZATION(, &, , false, false)
GENERATE_MOF_SPECIALIZATION(const, &, , false, false)
GENERATE_MOF_SPECIALIZATION(, &, noexcept, true, false)
GENERATE_MOF_SPECIALIZATION(const, &, noexcept, true, false)

GENERATE_MOF_SPECIALIZATION(, &&, , false, true)
GENERATE_MOF_SPECIALIZATION(const, &&, , false, true)
GENERATE_MOF_SPECIALIZATION(, &&, noexcept, true, true)
GENERATE_MOF_SPECIALIZATION(const, &&, noexcept, true, true)

#undef GENERATE_MOF_SPECIALIZATION

} // namespace snap::rhi::common
