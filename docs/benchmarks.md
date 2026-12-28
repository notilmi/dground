# `dground` Benchmarks (Milestone 7)

Measured on localhost (`127.0.0.1`) using `dground_bench` (Release build, Windows x64, 4 `ground` `io_context` worker threads).

## Configuration

- **Drones**: 100
- **Telemetry rate**: 20 Hz per drone (2,000 packets/sec total)
- **Duration**: 5 seconds (10,000 packets total)
- **Ground `io_context` threads**: 4 (dedicated strand per WebSocket session, atomic stats counters, by-value 14-byte packet copies)

## Results

| Metric | Observed Value | Target | Status |
| :--- | :--- | :--- | :--- |
| Packets sent (`sim`) | 10,000 | — | — |
| Packets accepted (`ground`) | 10,000 | 10,000 | — |
| Internal packet loss (`ground_lost`) | 0 | 0 (NFR-01) | **PASS** |
| WebSocket frames received | 10,000 | 10,000 | **PASS** |
| Latency min | 0.131 ms | — | — |
| Latency p50 | 1.418 ms | — | — |
| Latency p95 | 2.292 ms | ≤ 100 ms (NFR-02) | **PASS** |
| Latency p99 | 2.639 ms | — | — |
| Latency max | 4.554 ms | — | — |

## Command Used

```powershell
.\build\Release\dground_bench.exe --drones 100 --rate 20 --duration 5 --threads 4
```
