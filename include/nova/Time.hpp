#pragma once

// ============================================================
//  <nova/Time.hpp> — ek hi include me poora Time module
//
//      #include <nova/Time.hpp>
//      nova::Duration d = nova::Duration::seconds(90);
//      nova::Timer timer;
//      nova::Clock clock;              // ya nova::Clock mock(true)
//      nova::Timezone ist = nova::Timezone::fixed(330, "IST");
// ============================================================

#include <nova/Time/Clock.hpp>
#include <nova/Time/Duration.hpp>
#include <nova/Time/Timer.hpp>
#include <nova/Time/Timezone.hpp>
