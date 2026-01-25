//
// Created by Vanishment on 2025/12/28.
//

#ifndef SPAN_H
#define SPAN_H
template <typename T>
struct Span {
private:
    T* data;
    int length;

public:
    typedef void allocator_type;

    Span() : data(nullptr), length(0) {}
    Span(T* data, int length) : data(data), length(length) {}

    // TODO: this method is used to remove const qualifier, we may remove this method in later version (since it is unsafe)
    Span(const Span<const T>& other) : data(const_cast<T*>(other.data)), length(other.length) {}

    template<typename U>
    friend struct Span;
    // automatic const type cast is supported (Span<T> -> Span<const T>)
    template<typename U, typename = std::enable_if_t<std::is_convertible_v<U*, T*>>>
    Span(const Span<U>& other) : data(other.data), length(other.length) {}

    T& operator[](int index) {
        assert(index >= 0 && index < length);
        return data[index];
    }
    const T& operator[](int index) const {
        assert(index >= 0 && index < length);
        return data[index];
    }
    const Span<T> Subspan(int offset, int len) const {
        assert(offset >= 0 && offset + len <= length);
        return Span<T>(data + offset, len);
    }
    Span<T> Subspan(int offset, int len) {
        assert(offset >= 0 && offset + len <= length);
        return Span<T>(data + offset, len);
    }
    int Size() const {
        return length;
    }
};
#endif //SPAN_H
