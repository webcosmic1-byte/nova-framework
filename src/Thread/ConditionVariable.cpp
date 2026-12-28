// ============================================================
//  nova::ConditionVariable — implementation
// ============================================================

#include <nova/Thread/ConditionVariable.hpp>

namespace nova {

void ConditionVariable::wait(Mutex& mutex)
{
    // mutex caller ne lock kiya hai — adopt_lock se wo hamara ban jata hai,
    // wait ke baad release() se wapas caller ke paas (uska Lock unlock karega)
    std::unique_lock<std::mutex> lock(mutex.native(), std::adopt_lock);
    try {
        cv_.wait(lock);
    } catch (...) {
        // condition_variable::wait exception par bhi mutex wapas lock kar deta hai
        lock.release();   // ~unique_lock unlock na kare, caller ka Lock karega
        throw;
    }
    lock.release();
}

void ConditionVariable::notifyOne() { cv_.notify_one(); }

void ConditionVariable::notifyAll() { cv_.notify_all(); }

} // namespace nova
