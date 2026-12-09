# MarketReplay

A dependency-free **C++20 price-time matching and deterministic replay lab** with an independent Python oracle and a reproducible synthetic benchmark.

The useful question is whether an engine preserves order semantics under adversarial updates, and what a precisely defined workload actually costs. This project measures those properties. It does not model a real venue, promise profitable strategies, or label an in-memory number as exchange latency.

## Build and run

Requires a C++20 compiler, Make and Python 3. No Python packages are needed.

```sh
make
make test
make sanitize
printf 'A 1 S 100 10\nA 2 B 101 6\nC 1\n' | ./build/marketreplay
make bench
```

`make test` compares every output against a separately implemented, insertion-list Python reference. `make sanitize` repeats the same suite under AddressSanitizer and UndefinedBehaviorSanitizer.

## Matching contract

Each whitespace-delimited input line is one event:

| Event | Format | Meaning |
|---|---|---|
| Add | `A id B\|S price qty` | Add a limit order, matching crossed opposite orders before resting |
| Cancel | `C id` | Cancel the remaining quantity of an active order |
| Replace | `R id price qty` | Cancel/re-enter an active order with the same side and ID, losing **all** time priority |

Prices are integer ticks and quantities are integer shares, each in `[1, 1,000,000,000]`. IDs are positive signed 64-bit integers and must be unique among active orders. Reuse after an order fully leaves the book is permitted. Numeric fields accept a leading sign; negative values fail domain validation. Malformed tokens, packed fields, unknown operations, trailing fields, overflow, unknown cancels/replaces and invalid quantities are rejected without changing the book. Rejected input produces `accepted:false` and no trades.

Orders execute at the **resting order's price**, using best price followed by FIFO within that price. Partially filled orders retain their existing time priority. Replace always loses priority, including a same-price quantity reduction; this is a deliberate lab rule, not a claim about every venue's amend protocol.

Every replay output is JSON:

```json
{"accepted":true,"trades":[[2,1,100,6]],"book":[[1,"S",100,4]]}
```

Trade rows are `[buy_id, sell_id, price_ticks, shares]`. Resting order rows are `[id, side, price_ticks, remaining_shares]`; bids are descending, asks ascending, and equal-price orders retain FIFO. A full state snapshot and invariant check follow each replay event. Those diagnostics are deliberately excluded from the core benchmark.

## Data structures and correctness

- `std::map` indexes prices, and a `std::list` maintains FIFO orders at each level.
- An `std::unordered_map` maps active IDs to side, price and stable list iterators, avoiding a linear search when cancelling or replacing.
- Empty levels and fully filled IDs are removed immediately. Copying a book is disabled because copied iterator indices would be invalid.
- `Book::check()` checks index/queue agreement, positive quantities, level consistency, active-ID count and the absence of a crossed resting book.
- The Python reference uses a flat insertion list and scans for eligible orders. It does not share the C++ indexing algorithm.

The final test suite checks **50,033 event states**: 50 independently seeded streams of 1,000 events, plus 33 targeted events. Every acceptance decision, trade and complete ordered book must match the oracle. Targeted cases cover best-price/FIFO partial fills, priority loss on replacement, invalid replacement atomicity, unknown IDs, duplicate IDs, numeric overflow, malformed packed tokens, and billion-share fills. Reference-side assertions also check incoming quantity conservation and uncrossed positive-quantity state. Separate fresh-process replays must produce exactly equal outputs.

## Frozen performance sample

See [`bench/sample-report.json`](bench/sample-report.json) for source and binary hashes, compiler, CPU/OS, build flags, command and all measured batch/replay samples.

| Measurement | Frozen local sample |
|---|---:|
| Median core throughput across 20 replays | **22.83 million events/second** |
| p50 duration of a **1,000-event batch** | **43.208 microseconds** |
| p99 duration of a **1,000-event batch** | **53.666 microseconds** |
| Timed workload | **2,000,000 events / 2,000 batches** |
| Untimed warmup | 3 complete 100,000-event replays |
| Background book | 1,024 passive orders across 128 price levels |

Apple M3 Pro, ARM64 macOS, Apple Clang 21, `-std=c++20 -O3 -DNDEBUG`. One process and one matching thread; no affinity pinning, dedicated host isolation or CPU-frequency locking. Results are machine/workload dependent.

The synthetic foreground repeats a five-event cycle: two same-price passive adds, a replace that moves the first order behind the second, an aggressive add producing two partial/full executions, and cancellation of the remainder. Thus events are **60% adds, 20% replacements and 20% cancels**. Foreground price rotates over 32 levels, while the background remains passive at distant prices. Resident orders rise from 1,024 to at most 1,026. Book construction is outside timing. The benchmark checks after each replay that all 1,024 background orders remain and validates the book.

Timing wraps each 1,000-call batch with two `steady_clock` reads. Timer overhead is included and was not separately subtracted. Percentiles use nearest rank over 2,000 batch durations. Per-replay throughput is `100,000 / sum(timed batch durations)`; the published throughput is the median of 20 replay rates. Warmups are excluded. Trade quantities/prices feed an emitted checksum to make executed work observable. Sorted raw samples are retained; sorting removes original time order but preserves the measured distribution.

**These are batch durations, not single-event tail latencies.** Parsing, JSON, snapshots, invariant scans, setup, I/O, IPC, networking, order gateways and exchange latency are excluded. The workload has predictable access patterns and few foreground orders; it does not establish performance under bursty, adversarial or realistic market traffic. There is no competing-engine speedup claim.

Reproduce the core benchmark with `make bench`. `python3 bench/run.py` records a fresh source-hashed report only if the frozen sample does not exist; move that file aside explicitly if you want a separate run. An earlier development sample was superseded after a parser-validation fix; the published source-matched sample was the first run on the final implementation, without tuning to its measured numbers.

## Deliberate scope

This is a standalone simulated exchange laboratory, not a reconstruction of a named venue or an implementation of any company's recruiting take-home. No actual assessment files were used. There are no live orders, feeds, FIX/ITCH parser, strategies, profit/Sharpe claims, queue-position fill assumptions, market-impact model, fees, hidden orders, self-trade prevention, auctions, persistence, distributed matching or lock-free/concurrent engine.

These omissions matter: accurate trade ordering does not by itself establish a realistic execution backtest. Use real feed/venue semantics and independent fill validation before drawing trading conclusions.

## Repository map

- `src/book.hpp`: indexed price-time matching core.
- `src/main.cpp`: strict input protocol, diagnostic replay and isolated core benchmark.
- `tests/differential.py`: independent list-based oracle and adversarial/random stream tests.
- `bench/run.py`: reproducibility metadata and immutable sample capture.
- `INTERVIEW.md`: design tradeoffs and defensible interpretation of results.
