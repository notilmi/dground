# Drone Ground Control — TODOLIST

## Milestone 0: Project & Dependency Setup
- [x] Update `CMakeLists.txt` for `dground` (C++20/23, Boost.Asio, Boost.Beast, test target)
- [x] Set up directory layout: shared protocol lib (`include/` + `src/`), `sim` executable, `ground` executable, `tests/`, and `web/` (Angular planned for M4)
- [x] Verify a minimal build + passing dummy test

## Milestone 1: Encode & Decode (Bit-Packed Telemetry + TCP Frames)
- [x] Implement 14-byte big-endian bit-reader / bit-writer (no bit-field struct overlay, zero-copy `std::span<const std::byte>` view)
- [x] Implement `TelemetryView` / `encode_telemetry` for all fields (version, type, drone ID, sequence, x, y, altitude, heading, battery, flags, padding)
- [x] Enforce validation rules on decode (size == 14, version == 1, type == 1, heading <= 359, battery <= 100; malformed input never crashes or reads OOB) — *FR-03, NFR-03, NFR-06*
- [x] Implement 2-byte length-prefixed 6-byte TCP command/ACK frame encoder & decoder
- [x] Add unit tests: 10,000 random round trips for telemetry + edge cases (malformed size, out-of-range heading/battery, sequence wrap-around)

## Milestone 2: UDP Telemetry (Simulator -> Ground Station)
- [x] Build `sim` drone state model & movement loop (1–100 drones, default 50, 20 Hz each) — *FR-01*
- [x] Send 14-byte UDP telemetry datagrams to `:9000` using single-threaded `io_context`
- [x] Build `ground` UDP receiver on `:9000` using non-owning `span` over the receive buffer
- [x] Reject & count invalid packets (wrong size, version, type, heading, battery) — *FR-03*
- [x] Verify `ground` prints decoded fields from `sim`

## Milestone 3: WebSocket Bridge (Ground Station -> Web Clients)
- [x] Add Boost.Beast WebSocket server on `:9002` inside `ground`
- [x] Broadcast accepted 14-byte packets unchanged as binary WebSocket frames (explicit 14-byte copy into per-session queue) — *FR-04*
- [x] Enforce per-session outbound queue: max 256 packets, drop oldest first, one outstanding write per socket — *NFR-04, NFR-05*
- [x] Verify two browser tabs / WS clients receive the identical live stream simultaneously

## Milestone 4: Web Radar (Angular Client)
- [ ] Scaffold Angular app (`web/`) with WebSocket service (binary frames -> telemetry decoder; text frames -> JSON)
- [ ] Port the 14-byte bit-level decoder and sequence-wrap rule (`(new - last) mod 65536`) to TypeScript
- [ ] Render live 2D canvas radar showing drone positions & headings — *FR-06*
- [ ] Add drone selection panel: altitude, battery, flags, last update time — *FR-07*
- [ ] Mark drones as stale after 1 second without telemetry — *FR-08*
- [ ] Verify 50 drones move smoothly and stale state triggers when `sim` pauses

## Milestone 5: TCP Commands & ACKs (End-to-End Control)
- [x] Add TCP command server on `:9001` in `sim` (read 2-byte length, close if != 6, process `return_home` / `hold` / `resume`, reply with ACK)
- [x] Add TCP command client in `ground` with reconnect on drop (fail pending commands, no auto-retry)
- [x] Wire WebSocket JSON requests (`{ requestId, droneId, command }`) -> `commandId` mapping -> 2-second timeout -> reply (`accepted` / `rejected` / `timeout`) only to the requesting client — *FR-09, FR-10*
- [ ] Add UI controls in Angular for `return_home`, `hold`, `resume` and visible command result status *(skipped: M4 excluded)*
- [x] Verify `return_home` visibly changes drone movement on the radar and reports `accepted` *(verified via C++ end-to-end WS->TCP->Fleet test)*

## Milestone 6: Loss, Reordering & Per-Drone Stats
- [x] Add configurable packet drop and reordering rates to `sim` — *FR-02*
- [x] Implement per-drone sequence tracking in `ground` (lost & late packet counters; still forward late packets) — *FR-05*
- [x] Surface packet stats (accepted, rejected, lost, late) for verification
- [x] Verify with 5% drop configured that reported loss is ~5%

## Milestone 7: Threads, Strands & Benchmarks
- [x] Scale `ground` to multi-threaded `io_context` with a dedicated `strand` per WebSocket session (pass queued data by value)
- [x] Benchmark 100 drones @ 20 Hz (2,000 pkt/s) for zero internal loss — *NFR-01*
- [x] Measure localhost end-to-end latency (target: 95% within 100 ms) — *NFR-02*
- [x] Record benchmark results in `docs/`
