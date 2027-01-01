// MinMaxQueue template ka translation unit — common types ke liye
// explicit instantiation.

#include <nova/Structures/MinMaxQueue.hpp>

namespace nova {

template class MinMaxQueue<int>;
template class MinMaxQueue<double>;

} // namespace nova
