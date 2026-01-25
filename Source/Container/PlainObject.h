//
// Created by Vanishment on 2025/12/30.
//

#ifndef PLAINOBJECT_H
#define PLAINOBJECT_H
#include <type_traits>
#include <utility>

template <typename T>
struct PlainObject {
    typedef void allocator_type;
    
    T value;

    // Default constructor
    PlainObject() = default;

    // Constructor from value
    template <typename U, typename = std::enable_if_t<std::is_constructible_v<T, U>>>
    PlainObject(U&& val) : value(std::forward<U>(val)) {}

    // Conversion constructor from PlainObject<U> when U is convertible to T
    template <typename U, typename = std::enable_if_t<std::is_convertible_v<U, T> && !std::is_same_v<U, T>>>
    PlainObject(const PlainObject<U>& other) : value(other.value) {}

    // Copy constructor
    PlainObject(const PlainObject&) = default;

    // Move constructor
    PlainObject(PlainObject&&) = default;

    // Copy assignment
    PlainObject& operator=(const PlainObject&) = default;

    // Move assignment
    PlainObject& operator=(PlainObject&&) = default;
};
#endif //PLAINOBJECT_H
