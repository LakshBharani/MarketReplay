# Discussing MarketReplay

## Why this project?

The project connects systems engineering with market mechanics: precise event semantics, data-structure tradeoffs, deterministic replay, independent correctness checking and careful performance measurement. It is not a trading strategy.

## Why `map` + FIFO list + ID index?

Ordered maps provide a clear best-price operation, queues give stable time priority and stable order iterators, and the ID index avoids scanning the book for cancellation. Insertion at a new price requires ordered-map work; cancellation has average constant-time ID lookup plus ordered-map lookup and node removal. Execution cost depends on the number of resting orders/levels consumed. There are still allocations, pointer chasing and hash/map overhead. A flat ladder or pooled nodes might improve locality, but require a price-domain assumption or additional complexity and measurement. No unmeasured improvement is claimed.

## What does replace mean?

A replace is cancel/re-enter with the same side and ID. It loses priority even when quantity shrinks. The old order is validated before removal, so a rejected update leaves state unchanged. Real venues differ; the contract must be explicit rather than borrowing whichever rule makes a test pass.

## How did you test it?

An independent Python reference keeps a flat insertion list and scans it. Every accepted/rejected event, ordered trade sequence and full book state is compared for 50,033 events, with deterministic replay checks. Targeted cases pin FIFO after replacement, resting-price execution, partial fills, quantity conservation, malformed tokens, overflow and rejected-update atomicity. C++ invariant checks execute after every CLI event. The same suite runs with ASan and UBSan.

A reviewer found that stream extraction could accept packed tokens such as `A 1B 100 1`. The parser was changed to tokenize first and require full integer-token consumption. Regression cases were added before the final frozen benchmark. This was a correctness fix, not performance tuning.

## What exactly is 22.83M events/s?

The median of 20 single-thread 100,000-event in-memory replays, timed in 1,000-event chunks after three warmups. The background has 1,024 resting orders over 128 levels; foreground repeats a predictable five-event add/replace/match/cancel cycle. The number excludes parsing, diagnostics, setup and networking. It is not order-to-wire latency or an estimate of a real trading system's capacity.

## What does p99 mean here?

The nearest-rank 99th percentile of **1,000-event batch durations**, across 2,000 measured batches. Dividing that batch p99 by 1,000 would not give single-event p99. Timer overhead is included. CPU affinity, frequency and other workloads were not controlled; hardware counters and allocator profiles were not recorded.

## What would you do next if requirements justified it?

First add realistic venue/feed semantics and observed traffic distributions, then measure contention, bursts, queue depths and allocation behavior. Use a traceable feed parser and controlled profiling before choosing a flatter layout or pooling. For strategy research, separately validate queue position, latency, fees, adverse selection and out-of-sample behavior. Do not infer alpha from a correct matching engine or synthetic benchmark.
