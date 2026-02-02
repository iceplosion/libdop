//
// Created by Vanishment on 2026/01/02.
// Type Converter - Common for all backends
//

#ifndef TYPECONVERTER_H
#define TYPECONVERTER_H

#include "DispatcherDebugger.h"
#include "../Container/Span.h"
#include "../Container/PlainObject.h"
#include "../Container/Vector.h"
#include "../Container/Tileable.h"
#include <type_traits>
#include <utility>

// Type trait to detect Vector<T, Allocator>
template <typename T>
struct is_vector : std::false_type {};

template <typename T, typename TAllocator>
struct is_vector<Vector<T, TAllocator>> : std::true_type {
    using element_type = T;
};

// Type trait to detect TileableVector<T, Allocator>
template <typename T>
struct is_tileable_vector : std::false_type {};

template <typename T, typename TAllocator>
struct is_tileable_vector<TileableVector<T, TAllocator>> : std::true_type {
    using element_type = T;
};

// Helper to convert types for parallel execution
// Converts Vector<T> -> Span<T> for thread-local blocks
// Converts other types -> PlainObject<T> (copy of value)
// Preserves cv-qualifiers
template <typename T>
struct ContainerTypeConverter {
    using type = PlainObject<std::remove_cv_t<std::remove_reference_t<T>>>;

    static type Convert(const T& value, int offset, int length) {
        return PlainObject<std::remove_cv_t<std::remove_reference_t<T>>>{value};
    }
};

template <typename T, typename TAllocator>
struct ContainerTypeConverter<Vector<T, TAllocator>> {
    using type = Span<T>;

    static type Convert(const Vector<T, TAllocator>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

template <typename T>
struct ContainerTypeConverter<Span<T>> {
    using type = Span<T>;
    static type Convert(const Span<T>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for Span<T>& -> Span<T>, keep original size
template <typename T>
struct ContainerTypeConverter<Span<T>&> {
    using type = Span<T>;
    static type Convert(Span<T>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for const Span<T>& -> Span<T>, keep original size
template <typename T>
struct ContainerTypeConverter<const Span<T>&> {
    using type = Span<T>;
    static type Convert(const Span<T>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for Span<T>&& -> Span<T>, keep original size
template <typename T>
struct ContainerTypeConverter<Span<T>&&> {
    using type = Span<T>;
    static type Convert(Span<T>&& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// TODO: maybe it's better to remove following reference specific type, and user should make they called remove_reference_t
// Specialization for Vector<T> -> Span<T>, keep original size
template <typename T, typename TAllocator>
struct ContainerTypeConverter<Vector<T, TAllocator>&> {
    using type = Span<T>;

    static type Convert(Vector<T, TAllocator>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for const Vector<T> -> Span<T>, keep original size
template <typename T, typename TAllocator>
struct ContainerTypeConverter<const Vector<T, TAllocator>&> {
    using type = Span<T>;

    static type Convert(const Vector<T, TAllocator>& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for Vector<T>&& -> Span<T>, keep original size
template <typename T, typename TAllocator>
struct ContainerTypeConverter<Vector<T, TAllocator>&&> {
    using type = Span<T>;

    static type Convert(Vector<T, TAllocator>&& value, int offset, int length) {
        return value.Subspan(0, value.Size());
    }
};

// Specialization for TileableVector<T>& -> Span<T> (TILED - split across threads)
template <typename T, typename TAllocator>
struct ContainerTypeConverter<TileableVector<T, TAllocator>&> {
    using type = Span<T>;

    static type Convert(const TileableVector<T, TAllocator>& value, int offset, int length) {
        if (value.Get().Size() == 0) {
            return Span<T>(nullptr, 0);
        }
        else {
            return value.Get().Subspan(offset, length);
        }
    }
};

// Specialization for const TileableVector<T>& -> Span<T> (TILED)
template <typename T, typename TAllocator>
struct ContainerTypeConverter<const TileableVector<T, TAllocator>&> {
    using type = Span<T>;       // TODO: Do we need support Span<const T>?

    static type Convert(const TileableVector<T, TAllocator>& value, int offset, int length) {
        if (value.Get().Size() == 0) {
            return Span<T>(nullptr, 0);
        }
        else {
            return value.Get().Subspan(offset, length);
        }
    }
};

// Specialization for TileableVector<T>&& -> Span<T> (TILED)
template <typename T, typename TAllocator>
struct ContainerTypeConverter<TileableVector<T, TAllocator>&&> {
    using type = Span<T>;

    static type Convert(TileableVector<T, TAllocator>&& value, int offset, int length) {
        if (value.Get().Size() == 0) {
            return Span<T>(nullptr, 0);
        }
        else {
            return value.Get().Subspan(offset, length);
        }
    }
};

// Specialization for TileableVector<T> (non-reference, value type) -> Span<T> (TILED)
template <typename T, typename TAllocator>
struct ContainerTypeConverter<TileableVector<T, TAllocator>> {
    using type = Span<T>;

    static type Convert(const TileableVector<T, TAllocator>& value, int offset, int length) {
        if (value.Get().Size() == 0) {
            return Span<T>(nullptr, 0);
        }
        else {
            return value.Get().Subspan(offset, length);
        }
    }
};

template <typename T>
struct ContainerTypeConverter<PlainObject<T>> {
    using type = PlainObject<T>;

    static type Convert(const PlainObject<T>& value, int offset, int length) {
        return value;
    }
};

template <typename T>
struct ContainerTypeConverter<PlainObject<T>&> {
    using type = PlainObject<T>;
    static type Convert(const PlainObject<T>& value, int offset, int length) {
        return value;
    }
};

template <typename T>
struct ContainerTypeConverter<const PlainObject<T>&> {
    using type = PlainObject<T>;
    static type Convert(const PlainObject<T>& value, int offset, int length) {
        return value;
    }
};

template <typename T>
struct ContainerTypeConverter<PlainObject<T>&&> {
    using type = PlainObject<T>;
    static type Convert(const PlainObject<T>& value, int offset, int length) {
        return value;
    }
};

// Primary template: handles general types
template <typename T, typename TAllocator=void>
struct LengthEvaluator {
    static size_t LengthOf(const T& value) {
        return 1;
    }
};

// Partial specialization for Vector<T, TAllocator>
template <typename T, typename TAllocator>
struct LengthEvaluator<Vector<T, TAllocator>> {
    static size_t LengthOf(const Vector<T, TAllocator>& value) {
        return value.Size();
    }
};

// Partial specialization for Span<T>
template <typename T>
struct LengthEvaluator<Span<T>> {
    static size_t LengthOf(Span<T> value) {
        return value.Size();
    }
};

// Partial specialization for TileableVector<T, TAllocator>
template <typename T, typename TAllocator>
struct LengthEvaluator<TileableVector<T, TAllocator>> {
    static size_t LengthOf(const TileableVector<T, TAllocator>& value) {
        return value.Get().Size();
    }
};

#endif //TYPECONVERTER_H

