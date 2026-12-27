# Time

Header: `#include <nova/Time.hpp>` (ya alag-alag: `nova/Time/Duration.hpp`, `Timer.hpp`, `Clock.hpp`, `Timezone.hpp`)

`Duration`, `Timer`, `Clock` (system + mock), `Timezone` (fixed / local / IANA).

## Duration

```cpp
#include <nova/Time/Duration.hpp>

nova::Duration d = nova::Duration::seconds(90);
d.toMinutes();        // 1.5
d.toSeconds();        // 90
d.asNanoseconds();    // 90000000000
d.toString();         // "1m 30s"

nova::Duration::milliseconds(500).toString();   // "500ms"
nova::Duration::minutes(2).toString();          // "2m"
nova::Duration::parse("1h 30m");                // 5400 seconds
nova::Duration::parse("500ms");
nova::Duration::fromSeconds(1.5);

d + nova::Duration::seconds(10);   // add
d - nova::Duration::seconds(10);   // sub
d * 2.0;                           // scale
d > nova::Duration::seconds(60);   // compare
```

Units: `ns`, `us`, `ms`, `s`/`sec`, `m`/`min`, `h`/`hr`, `d`/`day`.

## Timer

```cpp
#include <nova/Time/Timer.hpp>

nova::Timer timer;            // turant start
doKaam();
timer.elapsedMillis();        // ab tak ka time
timer.elapsedSeconds();
double lap = timer.lap();     // pichhle lap se ab tak (seconds)
timer.stop();
timer.reset();
```

`steady_clock` use karta hai — system time badalne se farq nahi padta.

## Clock (system + mock)

```cpp
#include <nova/Time/Clock.hpp>

nova::Clock real;                    // system clock
real.nowMillis();                    // epoch ms
real.nowSeconds();
real.monotonicMillis();

nova::Clock mock(true);              // mock clock, 0 se shuru
mock.advance(1000);                  // 1 second aage
mock.set(5000);                      // seedha set
mock.nowMillis();                    // 5000

// static shortcuts
nova::Clock::systemMillis();
nova::Clock::systemSeconds();
nova::Clock::monotonic();
```

Test me `Clock mock(true)` pass kar do — `sleep` ki zarurat nahi.

## Timezone

```cpp
#include <nova/Time/Timezone.hpp>

nova::Timezone utc = nova::Timezone::utc();
nova::Timezone ist = nova::Timezone::fixed(330, "IST");          // UTC+5:30
nova::Timezone local = nova::Timezone::local();                  // system local
nova::Timezone iana = nova::Timezone::iana("Asia/Kolkata");      // tzdata se

ist.offsetSeconds(1700000000);   // 19800
ist.offsetMinutes(1700000000);   // 330
ist.name();                      // "IST"

ist.toLocal(epochSeconds);       // epoch + offset
ist.toUtc(localSeconds);         // local - offset

nova::Timezone::availableIana(); // tzdata me kya kya hai (agar mile)
```

`iana()` system ka tzdata (`/usr/share/zoneinfo/<name>`, TZif) padhta hai — DST
bhi sahi aata hai (jaise `America/New_York` ke liye winter -5, summer -4).
tzdata na mile to `std::runtime_error` throw hota hai.
