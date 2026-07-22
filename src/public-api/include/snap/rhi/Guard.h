#pragma once

#include <snap/rhi/common/move_only_function.h>

namespace snap::rhi {

/**
 * @brief Move-only RAII guard that restores state with a non-throwing callback on destruction.
 */
struct Guard {
    using GuardDestroyFn = snap::rhi::common::move_only_function<void() noexcept>;

    /** @brief Creates an inactive guard. */
    Guard() noexcept = default;

    /** @brief Creates a guard that invokes @p destroyFn on destruction. */
    Guard(GuardDestroyFn&& destroyFn) noexcept : guardDestroyFn(std::move(destroyFn)) {}

    Guard(const Guard& other) = delete;

    /** @brief Transfers responsibility from @p other. */
    Guard(Guard&& other) noexcept : guardDestroyFn(std::move(other.guardDestroyFn)) {}

    Guard& operator=(Guard&&) = delete;

    /** @brief Invokes the stored restoration callback when active. */
    ~Guard() noexcept {
        if (guardDestroyFn) {
            guardDestroyFn();
        }
    }

private:
    GuardDestroyFn guardDestroyFn;
};

} // namespace snap::rhi
