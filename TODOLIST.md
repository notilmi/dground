# Drone Ground Control — TODOLIST

## Milestone 0: Project & Dependency Setup
- [x] Update `CMakeLists.txt` for `dground` (C++20, Boost.Asio, Boost.Beast, test target)
  - [x] Boost.Asio
  - [x] Boost.Beast
- [x] Set up directory layout: shared protocol lib (`include/` + `src/`), `sim` executable, `ground` executable, `tests/`, and `web/` (React)
- [x] Verify a minimal build + passing dummy test

## Milestone 1: Encode & Decode (Bit-Packed Telemetry + TCP Frames)
- [ ] Implement 14-byte big-endian bit-reader / bit-writer (no bit-field struct overlay, zero-copy `std::span<const std::byte>` view)
- [ ] Implement `TelemetryView` / `encode_telemetry` for all fields (version, type, drone ID, sequence, x, y, altitude, heading, battery, flags, padding)
- [ ] Enforce validation rules on decode (size == 14, version == 1, type == 1, heading <= 359, battery <= 100; malformed input never crashes or reads OOB) — *FR-03, NFR-03, NFR-06*
- [ ] Implement 2-byte length-prefixed 6-byte TCP command/ACK frame encoder & decoder
- [ ] Add unit tests: 10,000 random round trips for telemetry + edge cases (malformed size, out-of-range heading/battery, sequence wrap-around)

## Milestone 2: UDP Telemetry (Simulator -> Ground Station)
- [ ] Build `sim` drone state model & movement loop (1–100 drones, default 50, 20 Hz each) — *FR-01*
- [ ] Send 14-byte UDP telemetry datagrams to `:9000` using single-threaded `io_context`
- [ ] Build `ground` UDP receiver on `:9000` using non-owning `span` over the receive buffer
- [ ] Reject & count invalid packets (wrong size, version, type, heading, battery) — *FR-03*
- [ ] Verify `ground` prints decoded fields from `sim`

## Milestone 3: WebSocket Bridge (Ground Station -> Web Clients)
- [ ] Add Boost.Beast WebSocket server on `:9002` inside `ground`
- [ ] Broadcast accepted 14-byte packets unchanged as binary WebSocket frames (explicit 14-byte copy into per-session queue) — *FR-04*
- [ ] Enforce per-session outbound queue: max 256 packets, drop oldest first, one outstanding write per socket — *NFR-04, NFR-05*
- [ ] Verify two browser tabs / WS clients receive the identical live stream simultaneously

## Milestone 4: Web Radar (React Client)
- [ ] Scaffold React app (`web/`) with WebSocket service (binary frames -> telemetry decoder; text frames -> JSON)
- [ ] Port the 14-byte bit-level decoder and sequence-wrap rule (`(new - last) mod 65536`) to TypeScript
- [ ] Render live 2D canvas radar showing drone positions & headings — *FR-06*
- [ ] Add drone selection panel: altitude, battery, flags, last update time — *FR-07*
- [ ] Mark drones as stale after 1 second without telemetry — *FR-08*
- [ ] Verify 50 drones move smoothly and stale state triggers when `sim` pauses

## Milestone 5: TCP Commands & ACKs (End-to-End Control)
- [ ] Add TCP command server on `:9001` in `sim` (read 2-byte length, close if != 6, process `return_home` / `hold` / `resume`, reply with ACK)
- [ ] Add TCP command client in `ground` with reconnect on drop (fail pending commands, no auto-retry)
- [ ] Wire WebSocket JSON requests (`{ requestId, droneId, command }`) -> `commandId` mapping -> 2-second timeout -> reply (`accepted` / `rejected` / `timeout`) only to the requesting client — *FR-09, FR-10*
- [ ] Add UI controls in React for `return_home`, `hold`, `resume` and visible command result status
- [ ] Verify `return_home` visibly changes drone movement on the radar and reports `accepted`

## Milestone 6: Loss, Reordering & Per-Drone Stats
- [ ] Add configurable packet drop and reordering rates to `sim` — *FR-02*
- [ ] Implement per-drone sequence tracking in `ground` (lost & late packet counters; still forward late packets) — *FR-05*
- [ ] Surface packet stats (accepted, rejected, lost, late) for verification
- [ ] Verify with 5% drop configured that reported loss is ~5%

## Milestone 7: Threads, Strands & Benchmarks
- [ ] Scale `ground` to multi-threaded `io_context` with a dedicated `strand` per WebSocket session (pass queued data by value)
- [ ] Benchmark 100 drones @ 20 Hz (2,000 pkt/s) for zero internal loss — *NFR-01*
- [ ] Measure localhost end-to-end latency (target: 95% within 100 ms) — *NFR-02*
- [ ] Record benchmark results in `docs/`
