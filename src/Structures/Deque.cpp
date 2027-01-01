// Deque template ka translation unit — common types ke liye explicit instantiation.

#include <nova/Structures/Deque.hpp>

#include <string>

namespace nova {

template class Deque<int>;
template class Deque<std::string>;

} // namespace nova
