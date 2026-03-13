# Thread Pool

A fixed-size, header-only C++17 thread pool with typed futures.

---

## What is a Thread Pool and Why Do We Need One?

Every time you create a `std::thread`, the OS has to allocate a stack, register the
thread with the scheduler, and tear it all down when it exits. For short tasks this
overhead — typically 10–100 microseconds — can exceed the work itself.

A thread pool solves this by creating a fixed number of threads once at startup and
keeping them alive for the lifetime of the program. Instead of spawning a new thread
per task, you drop work into a shared queue and one of the waiting threads picks it
up immediately. The threads are never destroyed and recreated — they just sleep when
there is nothing to do.

This pattern shows up everywhere in systems software: web servers, game engines,
database query executors, compilers, OS schedulers, and media pipelines all use
some form of task queue with a fixed worker pool.

---

## Project Structure
```
thread_pool/
├── include/
│   └── thread_pool.hpp     # Full implementation (header-only)
├── src/
│   └── main.cpp            # Demos and benchmarks
├── Makefile
└── README.md
```

The implementation lives entirely in the header because the `enqueue()` method is a
C++ template. Templates must be visible at the call site (where you write
`pool.enqueue(...)`), so they cannot be compiled into a separate `.cpp` file and
linked later the way normal functions can.

---

## Build & Run
```bash
make        # compiles with clang/g++ -std=c++17 -O2 -pthread
make run    # build + execute
make clean  # remove binary
```

---

## How It Works

### 1. The Worker Loop

When the pool is constructed, it spawns `num_threads` worker threads. Each one runs
an infinite loop that looks like this:
```
loop forever:
    acquire the queue lock
    sleep until: (pool is stopping) OR (there is a task in the queue)
    if stopping AND queue is empty → exit the thread
    pop one task off the front of the queue
    release the lock                ← important: released BEFORE executing
    execute the task
```

The key detail is that the lock is released before `task()` is called. If we held the
lock during execution, only one worker could ever run at a time, defeating the entire
point.

The sleeping is done with a **condition variable** (`std::condition_variable`). This
is a synchronization primitive that lets a thread sleep with zero CPU usage until
another thread explicitly wakes it up. This is far better than a busy-spin loop that
would waste an entire core checking the queue millions of times per second.

### 2. Submitting Work with `enqueue()`
```cpp
auto future = pool.enqueue([](int x) { return x * x; }, 7);
int result = future.get(); // blocks until the task completes, then returns 49
```

`enqueue()` does three things:

**Step 1 — Wrap the callable in a `std::packaged_task`.**
A `packaged_task` is a wrapper around any callable that connects it to a
`std::future`. When the task runs, its return value (or any exception it throws) is
stored internally and becomes available through the future.

**Step 2 — Erase the type.**
The queue stores `std::function<void()>` — a type-erased wrapper that can hold any
callable with no arguments and no return value. This keeps the queue simple and
homogeneous. The return value isn't lost; it lives inside the `packaged_task` which
is kept alive by a `shared_ptr`.

**Step 3 — Notify one worker.**
`condition_.notify_one()` wakes exactly one sleeping worker thread. Waking all of
them (`notify_all`) would cause a "thundering herd" — every worker races for the
lock, only one wins, the rest go back to sleep, wasting CPU time.

### 3. Getting the Result Back

`future.get()` blocks the calling thread until the task has finished executing, then
returns the result. If the task threw an exception, `get()` re-throws it. This is how
Demo 3 (exception propagation) works — the exception crosses thread boundaries
transparently through the future.

### 4. Graceful Shutdown

The destructor does three things in order:
```cpp
// 1. Signal all workers to stop (under the lock so they see it correctly)
{ lock; stop_ = true; }

// 2. Wake every sleeping worker so they can check the stop flag
condition_.notify_all();

// 3. Wait for every worker to finish its current task and exit
for (auto& w : workers_) w.join();
```

Workers that are mid-task finish before checking `stop_`. Workers drain any remaining
queued tasks before exiting (the loop condition is `stop_ && empty`, not just `stop_`).
No tasks are dropped on shutdown.

---

## What We Learned Building the Benchmark

Building the benchmark revealed three important systems programming lessons.

### Lesson 1: Not All Work Benefits from Parallelism

The first benchmark used recursive Fibonacci (`fib(42)`). It produced a speedup of
**less than 1x** — the parallel version was *slower* than serial. The reason: `fib`
makes hundreds of millions of tiny recursive function calls. With 14 threads all
recursing simultaneously, the CPU instruction cache, branch predictor, and call stack
memory get shared and thrashed. Each individual task ended up taking 2x longer in
parallel than it did serially, erasing any benefit from having more cores.

The fix was switching to a tight arithmetic loop (`sqrt` over 10M iterations) with no
recursion and predictable memory access. That workload scales cleanly.

**Rule of thumb:** parallelism helps when tasks are independent, CPU-bound, and
cache-friendly. It hurts when tasks compete for shared hardware resources.

### Lesson 2: Compilers Are Smarter Than You Think

An early version of the serial benchmark measured **0 ms**. The compiler looked at:
```cpp
for (int i = 0; i < kTasks; ++i)
    cpu_work(kWorkSize); // return value discarded
```

It determined the result was never used and eliminated the entire loop. The fix is to
accumulate the return value into a variable that is later printed, giving the compiler
a reason to keep the computation. Production benchmarking tools like Google Benchmark
provide `DoNotOptimize()` for exactly this purpose.

**Rule of thumb:** always verify your benchmark is doing real work. If a number looks
suspiciously fast, suspect dead-code elimination.

### Lesson 3: `hardware_concurrency()` Lies on Heterogeneous Chips

On Apple Silicon (M-series), `std::thread::hardware_concurrency()` returns all logical
cores — including **efficiency cores (E-cores)** that are 3–4x slower than performance
cores (P-cores) for compute-intensive work. When the OS schedules tasks onto E-cores,
those tasks take much longer and become the bottleneck since the parallel timer waits
for the slowest task.
```bash
sysctl -n hw.perflevel0.logicalcpu   # P-core count on Apple Silicon
```

Intel's hybrid chips (Alder Lake and newer) have the same issue. For CPU-bound
workloads you want to pin workers to P-cores only. For I/O-bound or lightweight tasks,
E-cores are fine.

**Rule of thumb:** on heterogeneous hardware, measure with real workloads and real
core counts. Never assume all logical cores are equal.

---

## Benchmark Results (Apple M-series, 14 logical cores, 10P + 4E)

| Workload              | Serial  | Parallel | Speedup |
|-----------------------|---------|----------|---------|
| 100 x 10M sqrt ops    | 450 ms  | 69 ms    | 6.5x    |
| 10 000 small tasks    | —       | 26 ms    | —       |

Theoretical maximum on 14 cores is 14x. The actual 6.5x is explained by:
- 4 of 14 cores are E-cores (3–4x slower for compute work)
- Scheduling and synchronization overhead
- Memory bandwidth saturation across cores

---

## Suggested Next Improvements

1. **Work stealing** — give each worker its own deque; idle workers steal from the
   back of busy workers' deques. This reduces contention on the central queue and
   improves cache locality. Used in Intel TBB and most production thread pools.

2. **Priority queue** — replace `std::queue` with `std::priority_queue` so
   high-priority tasks preempt low-priority ones.

3. **Thread affinity** — use `pthread_setaffinity_np` to pin workers to specific
   CPU cores. Prevents the OS from migrating threads and improves cache reuse.

4. **Dynamic sizing** — monitor queue depth and spawn or retire workers based on
   load, rather than using a fixed count.

5. **Metrics** — instrument queue depth, task latency histogram, and per-worker
   utilization. Essential for diagnosing real-world performance issues.
