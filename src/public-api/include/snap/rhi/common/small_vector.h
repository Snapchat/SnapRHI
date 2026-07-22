#pragma once

#include <algorithm>
#include <array>
#include <cassert>
#include <compare>
#include <cstddef>
#include <cstdlib>
#include <initializer_list>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace snap::rhi::common {
/**
 * @brief A std::vector-like container with inline storage for N elements and
 * heap fallback when the inline capacity is exceeded.
 *
 * Small sizes are stored in-place (no allocation); once size exceeds @c N the
 * storage transparently grows on the heap like std::vector. Capacity never
 * shrinks back into the inline buffer once promoted to the heap.
 */
template<typename T, std::size_t N>
class small_vector {
public:
    using value_type = T;
    using size_type = std::size_t;
    using difference_type = std::ptrdiff_t;
    using reference = T&;
    using const_reference = const T&;
    using pointer = T*;
    using const_pointer = const T*;
    using iterator = T*;
    using const_iterator = const T*;
    using reverse_iterator = std::reverse_iterator<iterator>;
    using const_reverse_iterator = std::reverse_iterator<const_iterator>;

    static constexpr size_type inline_capacity = N;

    // =========================================================================
    // Constructors & Destructor
    // =========================================================================
    constexpr small_vector() noexcept = default;

    // The non-default constructors all delegate to the default constructor so
    // that *this is fully constructed by the time the body runs. That way, if
    // any element copy/move throws, ~small_vector() is invoked and cleans up
    // both the heap buffer and any successfully constructed elements.
    small_vector(const small_vector& other) : small_vector() {
        reserve(other._size);
        for (const auto& item : other) {
            emplace_back_unchecked(item);
        }
    }

    small_vector(small_vector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) : small_vector() {
        move_from(std::move(other));
    }

    small_vector(std::initializer_list<T> list) : small_vector() {
        reserve(list.size());
        for (const auto& item : list) {
            emplace_back_unchecked(item);
        }
    }

    template<class InputIt>
    small_vector(InputIt first, InputIt last) : small_vector() {
        if constexpr (std::random_access_iterator<InputIt>) {
            reserve(static_cast<size_type>(std::distance(first, last)));
            for (; first != last; ++first) {
                emplace_back_unchecked(*first);
            }
        } else {
            for (; first != last; ++first) {
                emplace_back(*first);
            }
        }
    }

    ~small_vector() {
        clear();
        if (is_on_heap()) {
            ::operator delete(_data, std::align_val_t{alignof(T)});
        }
    }

    small_vector& operator=(const small_vector& other) {
        if (this != &other) {
            clear();
            reserve(other._size);
            for (const auto& item : other) {
                emplace_back_unchecked(item);
            }
        }
        return *this;
    }

    small_vector& operator=(small_vector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (this != &other) {
            clear();
            if (is_on_heap()) {
                ::operator delete(_data, std::align_val_t{alignof(T)});
                _data = inline_ptr();
                _capacity = N;
            }
            move_from(std::move(other));
        }
        return *this;
    }

    // =========================================================================
    // Element Access
    // =========================================================================
    [[nodiscard]] reference operator[](size_type index) noexcept {
        assert(index < _size && "Index out of bounds");
        return _data[index];
    }

    [[nodiscard]] const_reference operator[](size_type index) const noexcept {
        assert(index < _size && "Index out of bounds");
        return _data[index];
    }

    [[nodiscard]] reference at(size_type index) {
        if (index >= _size)
            throw std::out_of_range("SmallVector::at");
        return _data[index];
    }

    [[nodiscard]] const_reference at(size_type index) const {
        if (index >= _size)
            throw std::out_of_range("SmallVector::at");
        return _data[index];
    }

    [[nodiscard]] reference front() noexcept {
        assert(_size > 0);
        return _data[0];
    }
    [[nodiscard]] const_reference front() const noexcept {
        assert(_size > 0);
        return _data[0];
    }
    [[nodiscard]] reference back() noexcept {
        assert(_size > 0);
        return _data[_size - 1];
    }
    [[nodiscard]] const_reference back() const noexcept {
        assert(_size > 0);
        return _data[_size - 1];
    }

    [[nodiscard]] pointer data() noexcept {
        return _data;
    }
    [[nodiscard]] const_pointer data() const noexcept {
        return _data;
    }

    // =========================================================================
    // Iterators
    // =========================================================================
    constexpr iterator begin() noexcept {
        return _data;
    }
    constexpr const_iterator begin() const noexcept {
        return _data;
    }
    constexpr const_iterator cbegin() const noexcept {
        return _data;
    }

    constexpr iterator end() noexcept {
        return _data + _size;
    }
    constexpr const_iterator end() const noexcept {
        return _data + _size;
    }
    constexpr const_iterator cend() const noexcept {
        return _data + _size;
    }

    reverse_iterator rbegin() noexcept {
        return reverse_iterator(end());
    }
    const_reverse_iterator rbegin() const noexcept {
        return const_reverse_iterator(end());
    }
    reverse_iterator rend() noexcept {
        return reverse_iterator(begin());
    }
    const_reverse_iterator rend() const noexcept {
        return const_reverse_iterator(begin());
    }

    // =========================================================================
    // Capacity
    // =========================================================================
    [[nodiscard]] bool empty() const noexcept {
        return _size == 0;
    }
    [[nodiscard]] constexpr size_type size() const noexcept {
        return _size;
    }
    [[nodiscard]] size_type capacity() const noexcept {
        return _capacity;
    }
    [[nodiscard]] bool is_small() const noexcept {
        return !is_on_heap();
    }

    void reserve(size_type new_capacity) {
        if (new_capacity > _capacity) {
            grow_to(new_capacity);
        }
    }

    // =========================================================================
    // Modifiers
    // =========================================================================
    void clear() noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (size_type i = 0; i < _size; ++i) {
                _data[i].~T();
            }
        }
        _size = 0;
    }

    void push_back(const T& value) {
        emplace_back(value);
    }

    void push_back(T&& value) {
        emplace_back(std::move(value));
    }

    template<typename... Args>
    reference emplace_back(Args&&... args) {
        if (_size == _capacity) {
            // Args may reference an existing element (e.g. v.emplace_back(v[0])).
            // Construct the new element into the new buffer *before* the old
            // storage is destroyed so the references stay valid.
            return grow_and_emplace_back(std::forward<Args>(args)...);
        }
        return emplace_back_unchecked(std::forward<Args>(args)...);
    }

    void pop_back() {
        assert(_size > 0 && "SmallVector::pop_back: Vector is empty");
        --_size;
        if constexpr (!std::is_trivially_destructible_v<T>) {
            _data[_size].~T();
        }
    }

    void resize(size_type new_size) {
        if (new_size > _size) {
            reserve(new_size);
            // Track each constructed element immediately so that if T() throws
            // mid-loop, ~small_vector() (or a subsequent clear()) destroys the
            // ones already built instead of leaking them.
            while (_size < new_size) {
                ::new (static_cast<void*>(_data + _size)) T();
                ++_size;
            }
        } else {
            if constexpr (!std::is_trivially_destructible_v<T>) {
                for (size_type i = new_size; i < _size; ++i) {
                    _data[i].~T();
                }
            }
            _size = new_size;
        }
    }

    // =========================================================================
    // Comparison Operators (C++20)
    // =========================================================================
    friend constexpr bool operator==(const small_vector& lhs, const small_vector& rhs) {
        if (lhs.size() != rhs.size())
            return false;
        return std::equal(lhs.begin(), lhs.end(), rhs.begin());
    }

    friend auto operator<=>(const small_vector& lhs, const small_vector& rhs) {
        return std::lexicographical_compare_three_way(lhs.begin(), lhs.end(), rhs.begin(), rhs.end());
    }

private:
    alignas(T) std::array<std::byte, sizeof(T) * N> _inline_storage;
    T* _data = inline_ptr();
    size_type _size = 0;
    size_type _capacity = N;

    T* inline_ptr() noexcept {
        return static_cast<T*>(static_cast<void*>(_inline_storage.data()));
    }
    const T* inline_ptr() const noexcept {
        return static_cast<const T*>(static_cast<const void*>(_inline_storage.data()));
    }

    bool is_on_heap() const noexcept {
        return _data != inline_ptr();
    }

    template<typename... Args>
    reference emplace_back_unchecked(Args&&... args) {
        T* ptr = _data + _size;
        ::new (static_cast<void*>(ptr)) T(std::forward<Args>(args)...);
        ++_size;
        return *ptr;
    }

    // Compute the next growth capacity (doubling from current, floored at N,
    // and rejecting requests that would overflow sizeof(T) * cap on multiply).
    static T* allocate_storage(size_type new_capacity) {
        if (new_capacity > std::numeric_limits<size_type>::max() / sizeof(T)) {
            throw std::bad_alloc{};
        }
        void* raw = ::operator new(sizeof(T) * new_capacity, std::align_val_t{alignof(T)});
        return static_cast<T*>(raw);
    }

    static void deallocate_storage(T* p) noexcept {
        ::operator delete(p, std::align_val_t{alignof(T)});
    }

    // Move (or copy, if the move ctor can throw and a copy ctor exists) existing
    // elements into [new_data, new_data + _size). On throw, destroys any
    // partially constructed elements before rethrowing.
    void relocate_to(T* new_data) {
        size_type constructed = 0;
        try {
            if constexpr (std::is_nothrow_move_constructible_v<T> || !std::is_copy_constructible_v<T>) {
                for (; constructed < _size; ++constructed) {
                    ::new (static_cast<void*>(new_data + constructed)) T(std::move(_data[constructed]));
                }
            } else {
                for (; constructed < _size; ++constructed) {
                    ::new (static_cast<void*>(new_data + constructed)) T(_data[constructed]);
                }
            }
        } catch (...) {
            for (size_type i = 0; i < constructed; ++i) {
                new_data[i].~T();
            }
            throw;
        }
    }

    void destroy_old_and_swap(T* new_data, size_type new_capacity) noexcept {
        if constexpr (!std::is_trivially_destructible_v<T>) {
            for (size_type i = 0; i < _size; ++i) {
                _data[i].~T();
            }
        }
        if (is_on_heap()) {
            deallocate_storage(_data);
        }
        _data = new_data;
        _capacity = new_capacity;
    }

    void grow_to(size_type new_capacity) {
        assert(new_capacity > _capacity);
        if (new_capacity < N) {
            new_capacity = N;
        }
        T* new_data = allocate_storage(new_capacity);
        try {
            relocate_to(new_data);
        } catch (...) {
            deallocate_storage(new_data);
            throw;
        }
        destroy_old_and_swap(new_data, new_capacity);
    }

    // Grow the buffer and append a new element constructed from args. The new
    // element is constructed FIRST so that args... may safely reference into
    // the old buffer (e.g. v.emplace_back(v[0])) without dangling.
    template<typename... Args>
    reference grow_and_emplace_back(Args&&... args) {
        size_type new_capacity = _capacity == 0 ? size_type{1} : _capacity * 2;
        if (new_capacity < N) {
            new_capacity = N;
        }
        // Need room for at least _size + 1.
        if (new_capacity <= _size) {
            new_capacity = _size + 1;
        }

        T* new_data = allocate_storage(new_capacity);

        // 1. Construct the new element while old storage is still live.
        try {
            ::new (static_cast<void*>(new_data + _size)) T(std::forward<Args>(args)...);
        } catch (...) {
            deallocate_storage(new_data);
            throw;
        }

        // 2. Relocate old elements. If that throws, destroy the new element too.
        try {
            relocate_to(new_data);
        } catch (...) {
            new_data[_size].~T();
            deallocate_storage(new_data);
            throw;
        }

        T* result = new_data + _size;
        destroy_old_and_swap(new_data, new_capacity);
        ++_size;
        return *result;
    }

    void move_from(small_vector&& other) noexcept(std::is_nothrow_move_constructible_v<T>) {
        if (other.is_on_heap()) {
            // Steal the heap buffer wholesale.
            _data = other._data;
            _size = other._size;
            _capacity = other._capacity;
            other._data = other.inline_ptr();
            other._size = 0;
            other._capacity = N;
        } else {
            // Source uses inline storage — we must move element-wise into ours.
            reserve(other._size);
            for (size_type i = 0; i < other._size; ++i) {
                emplace_back_unchecked(std::move(other._data[i]));
            }
            other.clear();
        }
    }
};
} // namespace snap::rhi::common
