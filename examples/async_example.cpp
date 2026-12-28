// ============================================================
//  nova::Async — chhota example (Future, Promise, async, EventLoop)
//  Build: cmake -S . -B build -DNOVA_BUILD_EXAMPLES=ON && cmake --build build
//  Run:   ./build/example_async_example
// ============================================================

#include <nova/Async.hpp>

#include <chrono>
#include <iostream>
#include <vector>

int main()
{
    // ---- Promise + Future ----
    {
        nova::Promise<int> p;
        nova::Future<int> f = p.getFuture();
        p.setValue(42);
        std::cout << "promise/future : " << f.get() << "\n";
    }

    // ---- async + then ----
    {
        auto f = nova::async([] { return 20; })
                         .then([](int x) { return x + 22; });
        std::cout << "async then     : " << f.get() << "\n";
    }

    // ---- error + catchError ----
    {
        auto f = nova::async([]() -> int { throw std::runtime_error("boom"); })
                         .catchError([](std::exception_ptr) { return -1; });
        std::cout << "catchError     : " << f.get() << "\n";
    }

    // ---- whenAll ----
    {
        std::vector<nova::Future<int>> fs;
        for (int i = 1; i <= 4; ++i) fs.push_back(nova::async([i] { return i * i; }));
        auto all = nova::whenAll(fs);
        std::cout << "whenAll        :";
        for (int v : all.get()) std::cout << " " << v;
        std::cout << "\n";
    }

    // ---- EventLoop ----
    {
        nova::EventLoop loop;
        loop.post([] { std::cout << "post           : turant\n"; });
        loop.setTimeout([] { std::cout << "setTimeout     : 30ms baad\n"; },
                        std::chrono::milliseconds(30));

        int ticks = 0;
        nova::Task timer = loop.setInterval([&ticks] { ++ticks; }, std::chrono::milliseconds(10));
        loop.setTimeout([&timer, &loop] {
            timer.cancel();
            loop.stop();
        }, std::chrono::milliseconds(55));

        loop.run();
        std::cout << "interval ticks : " << ticks << "\n";
    }

    return 0;
}
