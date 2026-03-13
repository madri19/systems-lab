# Thread Pool — Personal Study Notes

These are my notes from building this project. Not for the portfolio — for me to
come back to and keep learning from.

---

## Concepts to Fully Understand

### std::mutex
A mutual exclusion lock. Only one thread can hold it at a time. Any other thread
that tries to lock it will block (sleep) until the holder releases it.
```cpp
std::mutex m;
m.lock();
// only one thread here at a time
m.unlock();
```

In practice always use `std::unique_lock` or `std::lock_guard` instead of calling
lock/unlock manually — they release automatically when they go out of scope (RAII),
so you can't forget to unlock even if an exception is thrown.
```cpp
std::unique_lock<std::mutex> lock(m); // locks here
// ... do work ...
                                       // unlocks automatically here
```

### std::condition_variable
Lets a thread sleep and wait for a condition to become true, without burning CPU.

Three operations:
- `wait(lock, predicate)` — releases the lock and sleeps until predicate returns true
- `notify_one()` — wakes one waiting thread
- `notify_all()` — wakes all waiting threads

Why not just poll in a loop? Because spinning wastes an entire core checking a
condition millions of times per second. A condition variable puts the thread to sleep
at the OS level and only wakes it when there is actually something to do.

Spurious wakeups: condition variables can wake up randomly even without a notify.
Always check the condition in a loop (or use the predicate form of wait, which does
this automatically).

### std::future and std::promise
A future/promise pair is a one-shot channel between two threads.

- The producer gets a `promise`, sets a value on it: `promise.set_value(42)`
- The consumer gets the matching `future`, waits for the value: `future.get()`

`get()` blocks until the value is ready, then returns it. If the producer threw an
exception instead, `get()` re-throws it on the consumer side.

### std::packaged_task
A `packaged_task` wraps a callable and connects it to a future automatically.
You don't have to manage the promise yourself.
```cpp
std::packaged_task<int(int)> task([](int x) { return x * x; });
std::future<int> f = task.get_future();
task(7);          // run the task
int result = f.get(); // 49
```

In the thread pool, we use `packaged_task<R()>` (no args, bound at enqueue time)
so the queue can store them all as `std::function<void()>`.

### std::function
A type-erased wrapper for any callable with a given signature. Lets you store
lambdas, function pointers, and functors all in the same container.
```cpp
std::function<void()> f = [] { std::cout << "hello\n"; };
f(); // works regardless of what the original callable was
```

The cost: heap allocation and a virtual call. For hot paths this matters; for a
task queue the task itself dominates, so it's fine.

### std::invoke_result_t
A compile-time type computation. Given a callable type F and argument types Args,
it tells you what the return type would be.
```cpp
// What does int(int) return when called with int?
std::invoke_result_t<decltype(func), int> // → int
```

Used in `enqueue()` to figure out what type of future to return.

### std::apply
Calls a function with arguments unpacked from a tuple.
```cpp
auto tup = std::make_tuple(1, 2, 3);
std::apply(my_func, tup); // same as my_func(1, 2, 3)
```

Used in `enqueue()` because we capture the arguments into a tuple at submit time,
then unpack them when the worker runs the task.

---

## Things That Tripped Me Up

### Why is the lock released before executing the task?
If we held the mutex during `task()`, only one thread could ever run a task at a
time — serial execution, no parallelism. The point of releasing the lock first is
that dequeuing is brief and serialized, but actual execution happens in parallel.

### Why `notify_one()` and not `notify_all()`?
If we call `notify_all()` when enqueuing a single task, all sleeping workers wake
up, race for the mutex, one wins and takes the task, and the rest go back to sleep.
That's wasted work — context switches and lock contention for nothing. `notify_one()`
wakes exactly one worker for exactly one task.

### Why does the destructor set `stop_` under the lock?
Because the workers read `stop_` inside `condition_.wait()`, which requires the
mutex. If we set `stop_` without the lock, a worker could be between releasing the
lock and going back to sleep, miss the flag, and sleep forever — a deadlock.

### Why is the pool non-copyable?
It owns `std::thread` objects. Threads can't be copied (copying a running thread
makes no sense). The mutex and condition variable also can't be copied. Explicitly
deleting copy/move operations makes the intent clear and prevents accidental errors.

---

## What the Benchmark Taught Me

### Lesson 1: fib is a bad parallel benchmark
Recursive fib with many threads trashes the CPU cache and branch predictor.
Each thread makes hundreds of millions of tiny recursive calls simultaneously,
competing for the same L1/L2 instruction cache. The result was 2x SLOWER in
parallel. Always choose workloads that are cache-friendly and independent.

### Lesson 2: Dead-code elimination
The compiler removed an entire benchmark loop because the return value was unused.
Result: 0ms. Fixed by accumulating into a variable that gets printed.
Remember: compilers are very good at eliminating work that has no visible effect.
Google Benchmark's `DoNotOptimize()` exists for this exact reason.

### Lesson 3: P-cores vs E-cores on Apple Silicon
`hardware_concurrency()` returned 14 but included 4 efficiency cores that are 3-4x
slower for compute work. Tasks scheduled to E-cores became the bottleneck since
the timer waits for the slowest task. Real speedup on this machine: 6.5x vs 14x
theoretical.

Same issue exists on Intel hybrid chips (Alder Lake+). Never assume all logical
cores are equal.

---

## Interview Questions to Practice

Try answering these out loud without looking at the code:

1. What is a thread pool and when would you use one instead of creating threads
   directly?

2. Walk me through what happens when I call `pool.enqueue(f, args...)`.

3. What is a condition variable and why is it better than a spin loop?

4. Why do we release the mutex before executing the task?

5. What happens if two threads call `enqueue()` at the same time?

6. How does the thread pool shut down without dropping tasks?

7. What is a future and how does exception propagation work across threads?

8. Why is `notify_one()` used instead of `notify_all()`?

9. Your benchmark showed worse-than-serial results. What would you investigate?

10. What would you change to make this pool production-ready?

---

## Topics to Study Next

- **Memory ordering** (`std::memory_order_relaxed`, `acquire`, `release`, `seq_cst`)
  — needed for the next project (lock-free structures)
- **Cache lines and false sharing** — why two variables on the same cache line can
  cause unexpected slowdowns in multithreaded code
- **Amdahl's Law** — formula for the theoretical max speedup from parallelism given
  a serial fraction
- **Work stealing** — the scheduling strategy used by Intel TBB and the C++ executor
  proposals; each worker has its own queue and steals from others when idle
- **RAII** — the pattern used throughout this code for safe resource management
  (locks, threads); worth understanding deeply

---

## Resources

- *C++ Concurrency in Action* by Anthony Williams — the definitive book on this topic
- cppreference.com — for any standard library type used here
- *Computer Systems: A Programmer's Perspective* (CS:APP) — cache, memory, OS basics
