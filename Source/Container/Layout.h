//
// Created by Vanishment on 2026/2/8.
//

#ifndef LAYOUT_H
#define LAYOUT_H
/// <spec>
/// Layout is used to define a data layout for multiple types stores in TypedContainer.
/// By creating Layout, multiple types can store togather with aligned index for each element.
/// And by specifying interleaveWidth, elements are chunked with specified number of elements. (So that they have better cache locality when accessed together)
/// Set interleaveWidth to -1 if we don't need to chunk them.
/// </spec>
template <typename ...T>
struct Layout {
    int interleaveWidth;
};
#endif //LAYOUT_H
