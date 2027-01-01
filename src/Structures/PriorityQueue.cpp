// PriorityQueue template ka translation unit — common types ke liye
// explicit instantiation.

#include <nova/Structures/PriorityQueue.hpp>

#include <functional>
#include <string>

namespace nova {

template class PriorityQueue<int>;
template class PriorityQueue<std::string>;
template class PriorityQueue<int, std::greater<int>>;

} // namespace nova
