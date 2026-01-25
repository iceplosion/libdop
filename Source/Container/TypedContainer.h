//
// Created by Vanishment on 2025/12/24.
//

#ifndef TYPEDCONTAINER_H
#define TYPEDCONTAINER_H

template <typename TElement>
struct TypeHandle {

};

class TypedContainer {
public:
    template<typename TContainer, typename TElement>
    TContainer* Create();       // TODO: implement Create

    template<typename TFrom, typename TDest>
    typedef TDest* (*TranslatorFunction)(TFrom* container);
    template<typename TFrom, typename TDest, typename TElement>
    void Translate(TranslatorFunction translator);

};
#endif //TYPEDCONTAINER_H
