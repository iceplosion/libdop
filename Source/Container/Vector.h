#ifndef VECTOR_H
#define VECTOR_H
#include <type_traits>
#include "Span.h"

template <typename T, typename TAllocator=void>
class Vector
{
private:
    T* data;
    size_t size;
    size_t capacity;

private:
    static size_t NextPowOfTwo(size_t n) {
        if (n == 0) return 1;
        --n;
        n |= n >> 1;
        n |= n >> 2;
        n |= n >> 4;
        n |= n >> 8;
        n |= n >> 16;
        if constexpr (sizeof(size_t) == 8) {
            n |= n >> 32;
        }
        return ++n;
    }

    void Grow(int newCapacity) {
        T* newData;
        if constexpr (!std::is_same_v<TAllocator, void>) {
            newData = TAllocator::Allocate(newCapacity);
        } else {
            newData = new T[newCapacity];
        }
        for (size_t i = 0; i < size; ++i) {
            if constexpr (std::is_move_constructible_v<T>) {
                new (&newData[i]) T(std::move(data[i]));
            } else if constexpr (std::is_copy_constructible_v<T>) {
                new (&newData[i]) T(data[i]);
            }
        }
        if (data != nullptr) {
            for (size_t i = 0; i < size; ++i) {
                data[i].~T();
            }
            if constexpr (!std::is_same_v<TAllocator, void>) {
                TAllocator::Deallocate(data);
            } else {
                delete[] data;
            }
        }
        data = newData;
        capacity = newCapacity;
    }
public:
    typedef TAllocator allocator_type;

    Vector() : Vector(0) {}
    Vector(int capacity) {
        if (capacity <= 0) {
            data = nullptr;
            size = capacity = 0;
        }
        else {
            if constexpr (!std::is_same_v<TAllocator, void>) {
                data = TAllocator::Allocate(capacity);
            } else {
                data = new T[capacity];
            }
            size = 0;
            this->capacity = capacity;
        }
    }

    Vector(const Vector& other) requires std::is_copy_assignable_v<T> {
        size = other.size;
        capacity = other.capacity;
        if (capacity > 0) {
            if constexpr (!std::is_same_v<TAllocator, void>) {
                data = TAllocator::Allocate(capacity);
            } else {
                data = new T[capacity];
            }
            for (size_t i = 0; i < size; ++i) {
                data[i] = other.data[i];
            }
        } else {
            data = nullptr;
        }
    }

    Vector(Vector&& other) noexcept {
        data = other.data;
        size = other.size;
        capacity = other.capacity;
        other.data = nullptr;
        other.size = other.capacity = 0;
    }
    ~Vector() {
        if (data != nullptr) {
            if constexpr (!std::is_same_v<TAllocator, void>) {
                TAllocator::Deallocate(data);
            } else {
                delete[] data;
            }
            data = nullptr;
            size = capacity = 0;
        }
    }
    T& operator[](int index) {
        return data[index];
    }
    const T& operator[](int index) const {
        return data[index];
    }

    // 拷贝赋值运算符：仅当 T 支持拷贝赋值时可用
    Vector& operator=(const Vector& other) requires std::is_copy_assignable_v<T> {
        if (this != &other) {
            this->~Vector();
            new (this) Vector(other);
        }
        return *this;
    }

    Vector& operator=(Vector&& other) noexcept {
        this->~Vector();
        data = other.data;
        size = other.size;
        capacity = other.capacity;
        other.data = nullptr;
        other.size = other.capacity = 0;
        return *this;
    }
    void PushBack(const T& value) {
        if (size == capacity) {
            Grow(NextPowOfTwo(size));
        }
        data[size++] = value;
    }
    size_t Size() const {
        return size;
    }
    size_t Capacity() const {
        return capacity;
    }
    void Resize(size_t newSize) {
        if (newSize > capacity) {
            Grow(NextPowOfTwo(newSize));
        }
        size = newSize;
    }

    Span<T> Subspan(int offset, int length) {
        return Span<T>(data + offset, length);
    }
    Span<const T> Subspan(int offset, int length) const {
        return Span<const T>(data + offset, length);
    }
};
#endif