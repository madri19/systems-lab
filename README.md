# Systems Lab

A portfolio of C++ systems engineering projects covering concurrency, performance,
hardware-aware design, and low-level infrastructure.

Built as a structured study program targeting senior/mid-level roles in:
- Systems and infrastructure engineering
- Embedded and real-time software
- Performance and compiler engineering
- Distributed systems

---

## Projects

### [Thread Pool](projects/thread_pool/)
A fixed-size C++17 thread pool with typed futures and graceful shutdown.

Concepts: condition variables, `std::future`, `std::packaged_task`, type erasure,
RAII shutdown, benchmarking methodology, P/E core asymmetry on Apple Silicon.

**Result:** 6.5x speedup on 14-core M-series (100 x 10M sqrt ops)

---

### Lock-Free Structures *(coming soon)*
Lock-free queue and stack using atomics and compare-and-swap.

Concepts: `std::atomic`, CAS loops, memory ordering, ABA problem.

---

### Log Processor *(coming soon)*
High-performance log ingestion pipeline.

Concepts: multithreaded batching, throughput measurement, memory efficiency.

---

### Distributed Tasks *(coming soon)*
Mini distributed task system with master/worker architecture.

Concepts: TCP communication, task scheduling, fault tolerance.

---

### Mini Compiler *(coming soon)*
Small language implementation: lexer → parser → AST → interpreter.

Concepts: tokenization, recursive descent parsing, tree walking.

---

## Interview Practice

Solutions to coding and systems problems organized by topic.
See [interview_practice/](interview_practice/).

---

## Study Plan

See [docs/study-plan.md](docs/study-plan.md) for the full preparation roadmap.

---

## Build Requirements

- C++17 or newer
- clang++ or g++
- macOS or Linux
- make

Each project has its own `Makefile`. From any project directory: `make run`
