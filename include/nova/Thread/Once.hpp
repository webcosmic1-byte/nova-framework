#pragma once

#include <mutex>

namespace nova {

// ============================================================
//  nova::Once — "ye kaam sirf ek hi baar" (thread-safe)
//
//  Usage:
//      nova::Once once;
//
//      // kai threads ek saath:
//      once.call([&]{ init(); });     // init() sirf pehli baar chalta hai,
//                                     // baaki threads wait karke aage badh jaate hain
//
//  std::call_once ka wrapper hai. Agar fn exception throw kare to
//  next call phir se try karega (std::call_once jaisa).
// ============================================================
class Once {
public:
    Once() = default;
    ~Once() = default;

    Once(const Once&) = delete;
    Once& operator=(const Once&) = delete;

    template <typename Fn>
    void call(Fn&& fn);

private:
    std::once_flag flag_;
};

template <typename Fn>
void Once::call(Fn&& fn)
{
    std::call_once(flag_, std::forward<Fn>(fn));
}

} // namespace nova
