# Project Structure — Drone Ground Control (`dground`)

## Directory Tree

```text
dground/
├── CMakeLists.txt                  # Root CMake build: dground_proto, dground_sim, dground_ground, tests
├── CMakePresets.json               # Configures build/ with vcpkg manifest toolchain
├── vcpkg.json                      # vcpkg manifest dependencies (boost-asio, boost-beast, gtest)
├── .clangd                         # clangd language server flags (vcpkg include, _WIN32_WINNT, C++23)
├── TODOLIST.md                     # Milestone 0–7 implementation checklist
├── docs/
│   ├── Drone Ground Control Requirements and Specification.md
│   ├── STRUCTURE.md                # This file
│   └── benchmarks.md               # (Planned: M7) NFR-01 / NFR-02 measurements
│
├── include/
│   └── dground/
│       └── proto/
│           ├── telemetry.hpp       # Zero-copy 14-byte TelemetryView, TelemetryData, encode/validate
│           ├── bit_cursor.hpp      # (Planned: M1) MSB-first bit reader/writer over std::span<const std::byte>
│           ├── command.hpp         # (Planned: M1) 6-byte TCP command/ACK structs & 2-byte length framing
│           └── sequence.hpp        # (Planned: M1) (new - last) mod 65536 wrap-around & loss/late rules
│
├── src/
│   ├── proto/                      # Pure C++23 protocol library (`dground_proto`, no Boost)
│   │   ├── telemetry.cpp           # Telemetry encode/decode & validation implementation
│   │   └── command.cpp             # (Planned: M1) TCP command/ACK frame codec
│   │
│   ├── sim/                        # Drone simulator executable (`dground_sim`)
│   │   ├── main.cpp                # Simulator entry point & io_context loop
│   │   ├── drone_fleet.hpp/.cpp    # (Planned: M2) 1–100 drone state, 20 Hz movement, command handling
│   │   ├── udp_sender.hpp/.cpp     # (Planned: M2/M6) UDP :9000 sender + configurable drop/reorder
│   │   └── tcp_cmd_server.hpp/.cpp # (Planned: M5) TCP :9001 command listener & ACK replies
│   │
│   └── ground/                     # Ground station executable (`dground_ground`)
│       ├── main.cpp                # Ground station entry point & io_context loop
│       ├── udp_receiver.hpp/.cpp   # (Planned: M2) UDP :9000 receiver -> zero-copy TelemetryView
│       ├── tracker.hpp/.cpp        # (Planned: M6) Per-drone sequence tracking (lost/late counters)
│       ├── tcp_cmd_client.hpp/.cpp # (Planned: M5) TCP :9001 client, reconnect, commandId/2s timeout map
│       └── ws_server.hpp/.cpp      # (Planned: M3/M7) Beast WS :9002, per-session strand & 256-pkt queue
│
├── tests/
│   ├── CMakeLists.txt              # GoogleTest target (`dground_tests`) + gtest_discover_tests
│   ├── test_app.cpp                # Smoke & telemetry unit tests
│   ├── test_command.cpp            # (Planned: M1) TCP framing & invalid-length tests
│   └── test_sequence.cpp           # (Planned: M1) Sequence wrap-around, duplicate & late tests
│
└── web/                            # (Planned: M4) Angular + RxJS + Canvas radar client
    ├── package.json
    ├── angular.json
    └── src/app/
        ├── core/
        │   ├── telemetry-decoder.ts # 14-byte bit-level decoder & sequence-wrap rule
        │   └── ground-ws.service.ts # Binary telemetry stream + JSON command/ACK client
        └── radar/
            ├── radar-canvas.component.ts  # 2D canvas positions, headings & stale (>1s) indicator
            └── drone-panel.component.ts   # Selected drone details & return_home/hold/resume controls
```

---

## Packages & Build Targets

### CMake Targets
| Target | Type | Links / Dependencies | Role |
| :--- | :--- | :--- | :--- |
| **`dground_proto`** | Static library | C++23 stdlib only (`PUBLIC` include dir `include/`) | Single source of truth for wire formats, bit-packing, validation, and sequence math. Kept Boost-free for fast unit testing. |
| **`dground_sim`** | Executable | `dground_proto`, `Boost::asio` (`PRIVATE`) | Simulates 1–100 drones at 20 Hz, sends UDP telemetry on `:9000` (with optional drop/reorder), and serves TCP commands on `:9001`. |
| **`dground_ground`** | Executable | `dground_proto`, `Boost::asio`, `Boost::beast` (`PRIVATE`) | Receives/validates UDP telemetry on `:9000`, tracks per-drone stats, bridges binary telemetry + JSON commands over WebSocket `:9002`, and relays TCP commands to `:9001`. |
| **`dground_tests`** | Test executable | `dground_proto`, `GTest::gtest_main` (`PRIVATE`) | Fast unit tests for protocol encoding, validation, framing, and sequence wrap-around. |

### External Packages (`vcpkg.json` manifest)
| Package | CMake Target | Used By | Purpose |
| :--- | :--- | :--- | :--- |
| **`boost-asio`** | `Boost::asio` | `dground_sim`, `dground_ground` | Async UDP/TCP sockets, timers, `io_context`, and `strand` concurrency. |
| **`boost-beast`** | `Boost::beast` | `dground_ground` | WebSocket server (`:9002`) handling binary telemetry frames and text JSON command/ACK frames. |
| **`gtest`** | `GTest::gtest_main` | `dground_tests` | Unit testing framework (`TEST`, `EXPECT_*`, CTest discovery). |

### Frontend (`web/`)
- **Angular + RxJS + HTML5 Canvas**: Independent of CMake; connects to `dground_ground` over WebSocket (`:9002`), decodes 14-byte binary telemetry frames, renders the live 2D radar, and sends/tracks JSON commands.
