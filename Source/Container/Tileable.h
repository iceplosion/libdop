//
// Created by Vanishment on 2026/1/2.
//

#ifndef TILEABLE_H
#define TILEABLE_H
#include "Vector.h"
#include <variant>

// TileableVector - Marker type for ParallelRangeFor tiling behavior
// Automatically determines ownership based on value category:
// - lvalue reference: stores pointer (non-owning, no deep copy)
// - rvalue reference: stores vector (takes ownership via move)
//
// Uses std::variant for optimal memory efficiency:
// - Size: 32 bytes (vs 40 bytes with ptr+owned+bool)
// - No wasted space: Only allocates active alternative
// - Type-safe: Impossible to access wrong state
template <typename T, typename TAllocator=void>
class TileableVector {
private:
    using VectorType = Vector<T, TAllocator>;
    using SpanType = typename Span<T>;

    std::variant<VectorType*, VectorType, SpanType> storage;

public:
    // Constructor for lvalue reference - does NOT own lifetime (stores pointer only)
    TileableVector(VectorType& vec) : storage(&vec) {}

    // Constructor for rvalue reference - takes ownership via move
    TileableVector(VectorType&& vec) : storage(std::move(vec)) {}

    TileableVector(const SpanType& vec) : storage(vec) {}

    SpanType Get() {
        if (std::holds_alternative<VectorType*>(storage)) {
            return std::get<VectorType*>(storage)->Subspan(0, std::get<VectorType*>(storage)->Size());
        } else if (std::holds_alternative<VectorType>(storage)) {
            return std::get<VectorType>(storage).Subspan(0, std::get<VectorType>(storage).Size());
        }
        else {
            return std::get<SpanType>(storage);
        }
    }

    Span<const T> Get() const {
        if (std::holds_alternative<VectorType*>(storage)) {
            return std::get<VectorType*>(storage)->Subspan(0, std::get<VectorType*>(storage)->Size());
        } else if (std::holds_alternative<VectorType>(storage)) {
            return std::get<VectorType>(storage).Subspan(0, std::get<VectorType>(storage).Size());
        }
        else {
            return std::get<SpanType>(storage);
        }
    }

    // Check if this TileableVector owns the data
    [[nodiscard]] bool OwnsData() const {
        return std::holds_alternative<VectorType>(storage);
    }
};
#endif //TILEABLE_H
