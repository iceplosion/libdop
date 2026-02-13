//
// Created by Vanishment on 2026/2/8.
//

#ifndef RELATION_H
#define RELATION_H

/// <spec>
/// Used in TypedContainer to define a relationship between different types of data.
/// For example, if we have a TypedContainer that stores both Position and Velocity components for entities, we can use Relation to indicate that the Position and Velocity at the same index belong to the same entity.
/// This allows us to maintain aligned indices across different types of data, enabling efficient access patterns when processing entities that have multiple components.
/// The index stored in Relation should correspond to the index of the related data in the TypedContainer, and it can be used to quickly look up related data across different types without needing to perform complex searches or mappings.
/// </spec>
template <typename T, typename U>
struct Relation {
    int index;
};
#endif //RELATION_H
