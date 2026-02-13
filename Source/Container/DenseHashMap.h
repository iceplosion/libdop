//
// Created by Vanishment on 2026/2/8.
//

#ifndef DENSEHASHMAP_H
#define DENSEHASHMAP_H

#include <functional>
#include "Vector.h"

/// <spec>
/// DenseHashMap is a hash map implementation that uses open addressing with linear probing for collision resolution.
/// It is designed to be memory efficient and cache-friendly, making it suitable for performance-critical applications.
/// The map supports basic operations such as adding, removing, and checking for the existence of keys, as well as accessing values using the subscript operator.
/// The implementation should handle resizing the underlying storage when the load factor exceeds a certain threshold to maintain efficient operations.
/// The map should also support move semantics for keys and values to optimize performance when possible.
/// The implementation should ensure that all operations have an average time complexity of O(1) under typical conditions, while also providing robust handling of edge cases such as hash collisions and resizing.
/// By default, the map should create a hash space double the size of current capacity. (Both of capacity and hash space should be powers of two for better performance)
/// It also supports iterate over all key-value pairs, and supports blocked range for iteration for parallel processing.
/// Data structure itself could don't be thread-safe, but it should be safe to read from multiple threads concurrently (When there is no writing).
/// </spec>
template <typename K, typename V>
class DenseHashMap {
private:
    struct Entry {
        K key;
        V value;
        bool isOccupied = false;
        bool isTombstone = false;
    };

    Vector<Entry> entries;
    int count;
    int capacity;

    size_t Hash(const K& key) const {
        return std::hash<K>{}(key);
    }

    void Rehash(int newCapacity) {
        Vector<Entry> oldEntries = std::move(entries);
        entries = Vector<Entry>(newCapacity);
        capacity = newCapacity; // Vector(capacity) initializes size to 0 but allocates. Wait.
        // Vector(n) sets size to 0 and capacity to n.
        // We need to manually construct/resize the vector to have 'capacity' elements?
        // Vector.h: Vector(int capacity) sets this->capacity = capacity, size = 0.
        // But for DenseHashMap we need addressable 'slots'.
        // So we should Resize? Vector.Resize() grows and potentially default constructs elements.
        entries.Resize(newCapacity);

        count = 0;
        for (int i = 0; i < oldEntries.Size(); ++i) {
            if (oldEntries[i].isOccupied) {
                Add(oldEntries[i].key, oldEntries[i].value);
            }
        }
    }

public:
    DenseHashMap() : count(0), capacity(0) {}

    void Add(const K& key, const V& value) {
        if (capacity == 0) {
            Rehash(16);
        } else if (count * 2 >= capacity) {
            Rehash(capacity * 2);
        }

        size_t idx = Hash(key) & (capacity - 1);
        while (entries[idx].isOccupied) {
            if (entries[idx].key == key) {
                // Update existing
                entries[idx].value = value;
                return;
            }
            idx = (idx + 1) & (capacity - 1);
        }

        // Found empty spot
        entries[idx].key = key;
        entries[idx].value = value;
        entries[idx].isOccupied = true;
        entries[idx].isTombstone = false;
        count++;
    }

    void Remove(const K& key) {
        if (capacity == 0) return;

        size_t idx = Hash(key) & (capacity - 1);
        int checks = 0;
        while (entries[idx].isOccupied || entries[idx].isTombstone) {
            if (entries[idx].isOccupied && entries[idx].key == key) {
                entries[idx].isOccupied = false;
                entries[idx].isTombstone = true;
                count--;
                return;
            }
            idx = (idx + 1) & (capacity - 1);
            checks++;
            if (checks >= capacity) return; // Full cycle
        }
    }

    bool Contains(const K& key) const {
        if (capacity == 0) return false;
        size_t idx = Hash(key) & (capacity - 1);
        int checks = 0;
        while (entries[idx].isOccupied || entries[idx].isTombstone) {
            if (entries[idx].isOccupied && entries[idx].key == key) {
                return true;
            }
            idx = (idx + 1) & (capacity - 1);
            checks++;
            if (checks >= capacity) return false;
        }
        return false;
    }

    V& operator[](const K& key) {
        if (capacity == 0) Rehash(16);
        size_t idx = Hash(key) & (capacity - 1);
        int checks = 0;
        while (entries[idx].isOccupied || entries[idx].isTombstone) {
            if (entries[idx].isOccupied && entries[idx].key == key) {
                return entries[idx].value;
            }
            idx = (idx + 1) & (capacity - 1);
             checks++;
            if (checks >= capacity) break; // Should not happen if load factor is managed
        }

        // Not found, insert default
        if (count * 2 >= capacity) {
            Rehash(capacity * 2);
            // Recompute index
            return operator[](key);
        }

        idx = Hash(key) & (capacity - 1);
        while (entries[idx].isOccupied) {
            idx = (idx + 1) & (capacity - 1);
        }

        entries[idx].key = key;
        entries[idx].value = V();
        entries[idx].isOccupied = true;
        entries[idx].isTombstone = false;
        count++;
        return entries[idx].value;
    }

    const V& operator[](const K& key) const {
         if (capacity == 0) throw "Key not found"; // Minimal error handling
        size_t idx = Hash(key) & (capacity - 1);
        int checks = 0;
        while(entries[idx].isOccupied || entries[idx].isTombstone) {
             if (entries[idx].isOccupied && entries[idx].key == key) {
                return entries[idx].value;
            }
            idx = (idx + 1) & (capacity - 1);
            checks++;
            if (checks >= capacity) break;
        }
        throw "Key not found";
    }

    // Iterator support could be added here
};

#endif //DENSEHASHMAP_H
