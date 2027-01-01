// LruCache template ka translation unit.
// Common types ke liye explicit instantiation — header-only se fayda: build
// me baar baar parse nahi hota aur galat instantiation jaldi pakdi jaati hai.

#include <nova/Structures/LruCache.hpp>

#include <string>

namespace nova {

template class LruCache<std::string, std::string>;
template class LruCache<int, int>;

} // namespace nova
