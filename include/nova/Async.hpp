#pragma once

// ============================================================
//  <nova/Async.hpp> — poora Async module ek include me
//
//      #include <nova/Async.hpp>
//
//      auto f = nova::async([]{ return 42; });
//      f.then([](int x) { ... });
//      nova::EventLoop loop;
//      loop.post([]{ ... });
// ============================================================

#include <nova/Async/EventLoop.hpp>
#include <nova/Async/Future.hpp>
#include <nova/Async/Promise.hpp>
#include <nova/Async/Task.hpp>
