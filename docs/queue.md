# Queue / Jobs aur Scheduler / Cron

Nova me background kaam (jobs) aur time-based kaam (cron jaisa schedule) dono
built-in hain. Dono chhote aur seedhe hain: **koi background thread nahi**
chhupa hua — aap khud `Worker` ya `runDue()` ko tick karte hain, isliye tests
me aur server ke andar dono jagah behaviour predictable rehta hai.

Ek hi include sab kuch le aata hai:

```cpp
#include <nova/Queue.hpp>      // Queue, Job, drivers, Worker, JobRegistry
#include <nova/Scheduler.hpp>  // Scheduler (cron)
```

---

## 1. Queue / Jobs

### 1.1 Job kya hai?

`nova::Job` sirf **data** hai — koi function pointer nahi. Isliye ise JSON me
likh kar disk par bhi rakha ja sakta hai.

```cpp
nova::Job job;
job.id = "job-1";                    // khaali chhodo to Queue::push uuid daal dega
job.name = "mail.send";              // handler ka naam
job.payload = nova::Json::object({{"to", nova::Json("a@b.c")}});
job.maxAttempts = 3;                 // 3 baar fail -> failed store
job.delay = 30;                      // 30 second baad hi available
job.availableAt = nova::Queue::now() + job.delay;   // epoch seconds
```

| Field | Matlab |
| --- | --- |
| `id` | unique id (Queue uuid v4 deta hai) |
| `name` | handler ka naam, e.g. `"mail.send"` |
| `payload` | handler ko milne wala `nova::Json` |
| `attempts` | kitni baar chala (fail hone par bhi ginti badhti hai) |
| `maxAttempts` | isse zyada fail -> failed store |
| `delay` | push ke waqt ka delay (seconds) |
| `availableAt` | epoch seconds; isse **pehle** job pop nahi hota |
| `lastError` | aakhri failure ka message |

`job.due(now)` batata hai ki job ab chalne layak hai ya nahi.
`job.toJson()` / `nova::Job::fromJson(j)` round-trip karte hain (file driver
isi par chalta hai).

### 1.2 Queue banane ke do tareeke

```cpp
nova::Queue queue;                          // memory driver (RAM)
nova::Queue disk = nova::Queue::file("queue_dir");   // file driver (disk)
```

Ya apna driver do (koi bhi `nova::QueueDriver` subclass):

```cpp
auto driver = std::make_shared<nova::MemoryQueue>();
nova::Queue one(driver);
nova::Queue two(driver);        // wahi driver, do facade — dono ek hi queue dekhte hain
```

`queue.driverName()` -> `"memory"` ya `"file"`.

### 1.3 push / pop

```cpp
std::string id = queue.push("mail.send", nova::Json::object({{"to", nova::Json("a@b.c")}}));
queue.push("report.build", nova::Json(), 60);   // 60 second baad

queue.size();               // kitne job bache (delayed bhi gine jaate hain)
queue.clear();              // queue khali (failed store ko nahi chhedta)

nova::Job job;
if (queue.pop(job)) {       // sabse pehla DUE job (FIFO), hata bhi deta hai
    // job.name, job.payload ...
}
queue.pop(job, someEpoch);  // apna time do (test me sleep kiye bina aage ka time)
```

* **FIFO**: push ke order me pehla job pehle nikalta hai.
* **delay**: `availableAt <= now` wale job hi pop hote hain. Delayed job
  time se pehle kabhi nahi nikalta — chahe wo queue me sabse aage ho.
* Queue khali / koi due job nahi -> `pop()` `false` deta hai.

### 1.4 Handler registry (`JobRegistry`)

Job ke **naam** ka handler — `name -> std::function<void(const Json&)>`:

```cpp
nova::JobRegistry registry;
registry.on("mail.send", [](const nova::Json& payload) {
    // payload["to"] ...
    // throw karo to job fail (retry/failed store)
});

registry.has("mail.send");          // true
registry.names();                   // {"mail.send"}
registry.handle("mail.send", payload);   // false = us naam ka handler nahi hai
registry.forget("mail.send");       // true = tha aur hata
registry.clear();
```

`Worker` ka apna registry hota hai (ya aap bahar ka registry pass kar sakte ho):

```cpp
nova::Worker worker(queue);                 // apna registry
nova::JobRegistry shared;
nova::Worker worker2(queue, shared);        // bahar ka registry
worker.on("mail.send", handler);            // shortcut
```

### 1.5 Worker — kaam karne wala

```cpp
nova::Queue queue;
nova::Worker worker(queue);

worker.on("mail.send", [](const nova::Json& payload) {
    // yahan asli kaam
});

worker.processNext();      // ek due job chali? true/false
worker.run(10);            // max 10 job, phir ruk jaata hai
worker.run();              // 0 = jab tak due job milti rahe
```

* `processNext()` -> `true` agar ek job chali (job **fail hui to bhi** `true`,
  kyunki wo chal to gayi).
* `run(maxJobs)` -> kitni job chali, wo return karta hai. `maxJobs = 0` ka
  matlab "jab tak due job milti rahe". Beech me koi due job na mile to loop
  ruk jaata hai (isliye ye khatarnak infinite loop nahi hai).
* `worker.stop()` -> stop flag on; agla `run()` kuch nahi chalayega.
  `worker.reset()` -> flag saaf. `worker.stopping()` -> flag padho.
  (Flag `std::atomic` hai, doosre thread se `stop()` safe hai.)
* `worker.processed()` / `worker.failed()` -> kul ginti.

**Fail hone par kya hota hai**

1. `job.attempts` ek se badhta hai.
2. Handler throw kare (ya us naam ka handler hi na ho) to `Queue::fail()`:
   * `attempts < maxAttempts` -> job **backoff** ke saath wapas queue me:
     `delay = backoff * 2^(attempts-1)` second.
   * warna job **failed store** me chali jaati hai (`lastError` ke saath).
3. Handler theek chala to job khatam, `worker.processed()` badhta hai.

`lastError` me exception ka `what()` (ya "no handler registered for job: X")
aa jaata hai.

### 1.6 Failed jobs

```cpp
queue.failed();              // failed store me kitne
queue.failedJobs();          // std::vector<nova::Job>
queue.retryFailed(id);       // ek failed job wapas queue me (attempts 0, turant available)
queue.retryAllFailed();      // saare wapas; kitne aaye, wo return
queue.forgetFailed(id);      // ek failed job hamesha ke liye hatao (true = hata)
queue.clearFailed();         // failed store khali
```

`retryFailed` job ko naye sire se `maxAttempts` mauke deta hai (attempts 0,
`lastError` saaf, `availableAt = now`).

### 1.7 Settings

```cpp
queue.setMaxAttempts(5);     // naye jobs ke liye (default 3)
queue.setBackoff(10);        // backoff ka base seconds (default 1; 0 = turant retry)
```

`queue.maxAttempts()` / `queue.backoff()` padhne ke liye.

### 1.8 File driver (disk par persistence)

```cpp
nova::Queue disk = nova::Queue::file("queue_dir");
disk.push("one", nova::Json(1));
disk.push("two", nova::Json(2));

nova::Queue again = nova::Queue::file("queue_dir");   // naya object/process
again.size();                                          // 2 — wahi queue
```

Folder structure:

```
<dir>/jobs/<seq>_<id>.json      queue me pada job
<dir>/failed/<seq>_<id>.json    failed store
```

* `<seq>` 10 digit zero-padded counter hai — file ke naam se hi FIFO order
  milta hai, isliye doosra instance bhi wahi order dekhta hai.
* File atomic likhi jaati hai (temp file + exclusive create), isliye adhoori file
  nahi banti; kharab file padhne par chhod di jaati hai, crash nahi hota.
* **Do process / do worker ek saath wahi folder use kar sakte hain:**
  * nayi job file **exclusive create** hoti hai (POSIX par temp + `link()`,
    Windows par `_O_CREAT|_O_EXCL`). Naam pehle se ho (EEXIST) to agla
    sequence number liya jaata hai — kisi doosre process ki job overwrite
    nahi hoti.
  * `pop()` pehle file ka naam badal kar **claim** karta hai
    (`<seq>_<id>.json.claimed-<pid>-<n>` — `rename()` atomic hai), phir
    padhta hai. Isliye do worker ek hi job nahi chala sakte; jo pehle
    rename karta hai wahi jeetta hai. Claimed file `.json` par khatam nahi
    hoti, isliye wo listing/ginti me nahi aati.
  * job abhi due nahi hai to claim ki hui file wapas usi naam par (ya naye
    sequence par) rakh di jaati hai.
  * likhna/rename fail ho to `FileIoError` aata hai — chup-chaap job gum nahi
    hoti (pehle temp delete ho jaata tha aur `push()` success bolta tha).
* `delay`, `attempts`, `lastError` — sab disk par rehta hai, process restart
  ke baad bhi waisa hi.

### 1.9 Poora example

```cpp
#include <nova/Queue.hpp>
#include <iostream>

int main() {
    nova::Queue queue = nova::Queue::file("storage/queue");
    queue.setBackoff(5);          // 5s, 10s, 20s ...

    nova::Worker worker(queue);
    worker.on("mail.send", [](const nova::Json& payload) {
        std::cout << "mail -> " << payload["to"].asString() << "\n";
    });

    queue.push("mail.send", nova::Json::object({{"to", nova::Json("a@b.c")}}));
    queue.push("mail.send", nova::Json::object({{"to", nova::Json("x@y.z")}}), 60);  // 60s baad

    worker.run(10);               // ab jo due hai, wo chala do

    std::cout << "left=" << queue.size() << " failed=" << queue.failed() << "\n";
    return 0;
}
```

Asli app me aap `worker.run(10)` ko apne loop/timer/thread se bulate rahein.

---

## 2. Scheduler / Cron

`nova::Scheduler` ek time-table hai: callback register karo, phir caller
**khud tick karta hai** (`runDue()`). Scheduler batata hai kaun sa kaam ab
due hai, chalata hai, aur `lastRun` yaad rakhta hai — isliye ek hi minute me
ek entry **ek hi baar** chalti hai (chahe aap second me 10 baar tick karo).

Time **local time** (`std::localtime`) me samjha jaata hai, granularity ek
minute hai.

### 2.1 Schedule ke prakar

```cpp
nova::Scheduler sched;

sched.everyMinute([]{ /* har minute */ }, "heartbeat");
sched.everyMinutes(5, []{ /* minute 0,5,10,15... */ });
sched.hourly(30, []{ /* har ghante, minute 30 par */ }, "half-past");
sched.daily("09:30", []{ /* roz 09:30 */ }, "morning-mail");
sched.daily(9, 30, []{ /* wahi cheez, (hour, minute) se */ });
sched.weekly(1, "08:00", []{ /* Monday 08:00 */ }, "weekly-report");  // 0 = Sunday
sched.cron("*/15 9-17 * * 1-5", []{ /* office hours me har 15 minute */ });
```

Har register call ek **id** (int, 1 se badhta hua) return karta hai.
Naam na do to expression hi naam ban jaata hai.

| Method | Kab chalta hai |
| --- | --- |
| `everyMinute` | har minute |
| `everyMinutes(n)` | jab `minute % n == 0` (n = 1..60) |
| `hourly(minute)` | har ghante, us minute par |
| `daily(hour, minute)` / `daily("HH:MM")` | roz us time par |
| `weekly(weekday, hour, minute)` / `weekly(weekday, "HH:MM")` | us din (0=Sun..6=Sat) us time par |
| `cron("m h dom mon dow")` | 5-field cron match |

Galat value par ye `std::invalid_argument` throw karte hain (e.g.
`everyMinutes(0)`, `daily("25:00")`, `weekly(7, ...)`, `cron("bad")`).

### 2.2 Cron expression

5 field: **minute hour day-of-month month day-of-week** (0 aur 7 dono Sunday).

```
*/15  9-17  *  *  1-5      office hours me har 15 minute
0     0     1  1  *       1 January 00:00
30    14    *  *  *       roz 14:30
0,30  *     *  *  *       har ghante minute 0 aur 30 par
10-20/2 *   *  *  *       minute 10,12,14,16,18,20
```

Field me `*`, `a`, `a-b`, `a,b,c`, `*/n`, `a-b/n` chalte hain. Range:
minute 0-59, hour 0-23, dom 1-31, month 1-12, dow 0-7.

Day rule standard cron jaisa hai: dom ya dow me se jo `*` **na** ho wo lagu
hota hai; dono restricted ho to koi ek match kare to chalega (OR).

Field matching seedha bhi check kar sakte ho (test/debug ke liye):

```cpp
nova::Scheduler::cronMatches("*/5 * * * *", /*min*/ 15, /*hour*/ 10,
                             /*dom*/ 1, /*month*/ 3, /*dow*/ 0);   // true
```

### 2.3 due / runDue

```cpp
std::int64_t now = nova::Scheduler::now();     // epoch seconds

sched.isDue(id, now);        // kya ye entry ab due hai?
sched.due(now);              // due ids ki list (chalate NAHI)
sched.runDue(now);           // due sab chalao; chali ids ki list return
sched.runDue();              // abhi ke time se
```

* `runDue()` due entries chalata hai aur unka `lastRun` + `runs` update karta hai.
* Callback lock ke **bahar** chalta hai — callback ke andar scheduler ko
  dobara use karna safe hai.
* Ek minute me ek entry ek hi baar — `lastRun` ka minute same ho to due nahi.
* Callback throw kare to exception bahar aata hai (runDue se).

### 2.4 Dekhna / hatana

```cpp
sched.list();          // std::vector<EntryInfo> — id, name, expression, kind, lastRun, runs, enabled
sched.get(id);         // std::optional<EntryInfo>
sched.lastRun(id);     // epoch seconds, 0 = kabhi nahi chala / nahi mila
sched.enable(id, false);   // band (due nahi)
sched.enable(id, true);    // phir on
sched.remove(id);      // true = tha aur hata
sched.clear();         // sab
sched.size();          // kitni entries
```

`EntryInfo::expression` padhne me aasan text hai: `"every minute"`,
`"every 5 minutes"`, `"hourly at :30"`, `"daily 09:30"`,
`"weekly Sun 08:00"`, `"cron: */15 9-17 * * 1-5"`.

### 2.5 Tick kaise karein

```cpp
nova::Scheduler sched;
sched.daily("09:30", []{ sendMorningMail(); }, "morning-mail");
sched.cron("*/5 * * * *", []{ cleanup(); }, "cleanup");

// server loop / thread me har 10-30 second:
while (running) {
    sched.runDue();            // jo due hai wo chal jayega
    sleep(20);
}
```

Kyunki Scheduler khud thread nahi banata, aap use apne event loop, thread
pool ya `nova::Thread` ke andar waise hi chala sakte ho jaise chahein —
aur tests me time aage-peeche kar ke deterministic bana sakte ho.

### 2.6 Test me time control

```cpp
// kisi bhi (year, month, day, hour, minute) ka epoch banao (local time)
std::tm tm{};
tm.tm_year = 2026 - 1900; tm.tm_mon = 3 - 1; tm.tm_mday = 1;
tm.tm_hour = 9; tm.tm_min = 30; tm.tm_isdst = -1;
std::int64_t t = static_cast<std::int64_t>(std::mktime(&tm));

sched.isDue(id, t);            // true/false — bina sleep kiye
sched.runDue(t);
```

Isi tarah Queue me `queue.pop(job, futureTime)` delayed job ko turant
"aage ka time" de kar test kar sakte ho.

---

## 3. Tests

| File | Kya cover hota hai |
| --- | --- |
| `tests/Queue/QueueTest.cpp` | Job JSON round-trip, push/pop FIFO, delay (time se pehle nahi), retry with backoff, failed store (list/retry/forget/clear), handler nahi hone par fail, Worker maxJobs + stop flag, JobRegistry, file driver persistence (naya instance, wahi folder) |
| `tests/Queue/SchedulerTest.cpp` | everyMinute due/not-due (usi minute me dobara nahi), everyMinutes, hourly, daily HH:MM, weekly, cron field matching (static helper), cron registration + due, `due()` list, `list()`/`enable()`/`remove()`/`clear()`, callback ke andar scheduler |

Chalane ke liye:

```bash
cmake --build build --target QueueTest SchedulerTest -j4
ctest --test-dir build -R "QueueTest|SchedulerTest" --output-on-failure
```

---

## 4. Design note (kyun aisa hai)

* **Driver sirf storage karta hai.** Retry/backoff/failed ka faisla `Queue`
  karta hai, isliye memory aur file driver ka behaviour bilkul same hai.
* **pop() ko `now` milta hai.** Isse delayed job ka rule ek jagah rehta hai
  aur tests bina `sleep` kiye time aage kar sakte hain.
* **Job me function pointer nahi.** Isliye job JSON me ja sakta hai — file
  driver, logs aur debugging sab aasan.
* **Scheduler me thread nahi.** Caller tick karta hai, isliye koi chhupa
  hua concurrency bug nahi aur shutdown simple hai.
