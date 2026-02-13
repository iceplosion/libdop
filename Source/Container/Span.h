//
// Created by Vanishment on 2025/12/28.
//

#ifndef SPAN_H
#define SPAN_H

#include <cstdint>
#include <cassert>
#include <type_traits>

template <typename T>
struct Span {
private:
    uint8_t* data;
    int length;
    int stride;  // stride in bytes

public:
    typedef void allocator_type;

    Span() : data(nullptr), length(0), stride(sizeof(T)) {}
    Span(T* data, int length, int stride = sizeof(T))
        : data(reinterpret_cast<uint8_t*>(data)), length(length), stride(stride) {}

    // TODO: this method is used to remove const qualifier, we may remove this method in later version (since it is unsafe)
    Span(const Span<const T>& other)
        : data(const_cast<uint8_t*>(other.data)), length(other.length), stride(other.stride) {}

    template<typename U>
    friend struct Span;
    // automatic const type cast is supported (Span<T> -> Span<const T>)
    template<typename U, typename = std::enable_if_t<std::is_convertible_v<U*, T*>>>
    Span(const Span<U>& other) : data(other.data), length(other.length), stride(other.stride) {}

    T& operator[](int index) {
        assert(index >= 0 && index < length);
        return *reinterpret_cast<T*>(data + index * stride);
    }
    const T& operator[](int index) const {
        assert(index >= 0 && index < length);
        return *reinterpret_cast<const T*>(data + index * stride);
    }
    const Span<T> Subspan(int offset, int len) const {
        assert(offset >= 0 && offset + len <= length);
        return Span<T>(reinterpret_cast<T*>(data + offset * stride), len, stride);
    }
    Span<T> Subspan(int offset, int len) {
        assert(offset >= 0 && offset + len <= length);
        return Span<T>(reinterpret_cast<T*>(data + offset * stride), len, stride);
    }
    int Size() const {
        return length;
    }
};
#endif //SPAN_H
