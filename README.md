# Drone Ground Control (`dground`)

A C++23 learning project that simulates a fleet of drones streaming bit-packed UDP telemetry to a ground station, bridging live binary frames and JSON commands over WebSocket, and relaying TCP commands/acknowledgements back to the simulator.

## Architecture

```text
dground_sim  --UDP :9000 (14B binary telemetry)-->  dground_ground  --WS :9002 (binary)-->  WebSocket clients
dground_sim  <--TCP :9001 (6B length-prefixed)--    dground_ground  <--WS :9002 (JSON)--    WebSocket clients
```

- **`dground_proto`** ([include/dground/proto/](include/dground/proto/), [src/proto/](src/proto/)): Pure C++23 protocol library (no Boost dependencies) for 14-byte MSB-first bit-packed telemetry (`TelemetryView` zero-copy view + `encode_telemetry`), 6-byte length-prefixed TCP command/ACK frames, and 16-bit sequence wrap-around tracking.
- **`dground_sim`** ([src/sim/](src/sim/)): Simulates 1–100 drones at 20 Hz, sends UDP telemetry with configurable packet drop and reordering rates, and serves TCP commands (`return_home`, `hold`, `resume`).
- **`dground_ground`** ([src/ground/](src/ground/)): Multi-threaded Boost.Asio/Beast ground station that validates UDP telemetry without copying into intermediate decode buffers, tracks per-drone lost/late packets, bridges 14-byte binary frames to WebSocket clients (256-packet drop-oldest queue per session), and routes JSON commands over TCP with a 2-second timeout.
- **`dground_bench`** ([src/bench/main.cpp](src/bench/main.cpp)): Localhost benchmark harness measuring throughput, internal loss (NFR-01), and end-to-end latency percentiles (NFR-02).

## Prerequisites

- CMake 3.20+
- C++23 compiler (MSVC / Visual Studio 2022+ on Windows)
- [vcpkg](https://vcpkg.io/) (manifest dependencies in [vcpkg.json](vcpkg.json): `boost-asio`, `boost-beast`, `boost-json`, `gtest`)

## Build & Test

Configure and build using [CMakePresets.json](CMakePresets.json):

```powershell
cmake --preset default
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

To build the Release benchmark binary:

```powershell
cmake --build build --config Release --target dground_bench
```

## Running

Start the ground station:

```powershell
.\build\Debug\dground_ground.exe --udp-port 9000 --tcp-host 127.0.0.1 --tcp-port 9001 --ws-port 9002 --threads 4 --stats-interval 2
```

Start the simulator (in another terminal):

```powershell
.\build\Debug\dground_sim.exe --drones 50 --rate 20 --drop 0.05 --reorder 0.02 --udp-host 127.0.0.1 --udp-port 9000 --tcp-port 9001
```

Start the Angular Web Radar (in a third terminal):

```powershell
cd web
pnpm exec ng serve
```

Then open `http://localhost:4200` in your browser.

### CLI Options

**`dground_sim`**
- `--drones <1..100>` (default `50`)
- `--rate <hz>` (default `20`)
- `--drop <0.0..1.0>` (default `0.0`)
- `--reorder <0.0..1.0>` (default `0.0`, delays selected packets by 20–80 ms)
- `--udp-host <host>` (default `127.0.0.1`)
- `--udp-port <port>` (default `9000`)
- `--tcp-port <port>` (default `9001`)
- `--quiet`

**`dground_ground`**
- `--udp-port <port>` (default `9000`)
- `--tcp-host <host>` (default `127.0.0.1`)
- `--tcp-port <port>` (default `9001`)
- `--ws-port <port>` (default `9002`)
- `--threads <n>` (default `1`)
- `--stats-interval <sec>` (default `2`, `0` disables)
- `--print-telemetry`

## WebSocket Protocol (`:9002`)

- **Binary frames**: Unchanged 14-byte telemetry datagrams forwarded from `dground_sim`.
- **Text frames (JSON)**:
  - Command request: `{"requestId": 17, "droneId": 4, "command": "return_home"}` (`command` is `"return_home"`, `"hold"`, or `"resume"`)
  - Command response (sent only to requesting client): `{"requestId": 17, "status": "accepted"}` (`status` is `"accepted"`, `"rejected"`, or `"timeout"`)
  - Stats query: `{"type": "stats"}` -> `{"type": "stats", "accepted": ..., "rejected": ..., "lost": ..., "late": ...}`

## Benchmark

Run `dground_bench` (100 drones @ 20 Hz = 2,000 pkt/s):

```powershell
.\build\Release\dground_bench.exe --drones 100 --rate 20 --duration 5 --threads 4
```

Recorded results are in [docs/benchmarks.md](docs/benchmarks.md) (0 internal loss; p95 latency 2.292 ms on localhost).

## Documentation

- [Requirements & Specification](docs/SPEC.md)
- [Project Structure](docs/STRUCTURE.md)
- [Benchmarks](docs/benchmarks.md)
- [Milestone Checklist](TODOLIST.md)
