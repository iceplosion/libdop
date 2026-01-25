//
// Example demonstrating automatic ownership determination in TileableVector
//

#include "../Source/Container/Tileable.h"
#include "../Source/Container/Vector.h"

void DemonstrateAutomaticOwnership() {
    // Example 1: Lvalue reference - NO ownership (just stores pointer)
    Vector<int> myVector(1000);
    for (int i = 0; i < myVector.Size(); ++i) {
        myVector[i] = i;
    }

    TileableVector<int> tile1(myVector);  // Lvalue -> stores pointer, no deep copy
    // sizeof: pointer (8 bytes) + Vector (24 bytes) + bool (1 byte) = ~33 bytes
    // But only uses pointer, no allocation

    // Verify it references the same data
    tile1.Get()[0] = 999;
    // myVector[0] is now 999 (same memory)

    // Example 2: Rvalue reference - TAKES ownership (moves)
    TileableVector<int> tile2(Vector<int>(500));  // Rvalue -> moves into owned
    // The temporary vector is moved, no copy

    // Example 3: From function return (rvalue)
    auto createVector = []() {
        Vector<int> temp(100);
        for (int i = 0; i < 100; ++i) {
            temp[i] = i * 2;
        }
        return temp;  // Returns by value (rvalue)
    };

    TileableVector<int> tile3(createVector());  // Rvalue -> moves, takes ownership
    // No deep copy, just move

    // Example 4: Explicit std::move for ownership transfer
    Vector<int> original(200);
    TileableVector<int> tile4(std::move(original));  // Rvalue -> takes ownership
    // original is now in moved-from state, tile4 owns the data

    // Check ownership at runtime
    if (tile1.OwnsData()) {
        // Won't happen - tile1 is non-owning
    }

    if (tile2.OwnsData()) {
        // This is true - tile2 owns its data
    }
}

// Key Benefits:
// 1. Automatic ownership - no need for explicit tags or helper functions
// 2. No unnecessary copies - lvalue refs use pointer, rvalues are moved
// 3. Natural C++ semantics - follows expected lvalue/rvalue behavior
// 4. Simple API - just construct with your vector

int main() {
    DemonstrateAutomaticOwnership();
    return 0;
}

