# Drone Ground Control: Requirements and Specification

Ilmi · Draft v0.1 · 25 December 2026

## Overview

A learning project in C++ that streams simulated drone telemetry to a ground station and shows it on a live web radar. It exercises UDP and TCP sockets with Boost.Asio, WebSocket with Boost.Beast, bit-level zero-copy deserialization and multithreading.

### Goals

- Make networking behaviour visible, including loss and reordering.
- Decode a bit-packed message directly from the receive buffer.
- Keep the radar close to live, even when a client is slow.

### Out of scope for v1

- Real drone hardware or flight control.
- Authentication, TLS and access from outside localhost.
- Telemetry history or a database.
- WebRTC and WebTransport.

## Architecture

```
Drone simulator  --UDP :9000 telemetry-->     Ground station  --WS :9002 binary-->  Web client
Drone simulator  <--TCP :9001 commands/ACK--> Ground station  <--WS :9002 JSON-->   Web client
```

| Component | Technology | Responsibility |
| --- | --- | --- |
| Drone simulator | C++20, Boost.Asio | Moves drones, sends telemetry, listens for TCP commands |
| Ground station | C++20, Boost.Asio and Beast | Validates packets, tracks statistics, bridges to WebSocket, relays commands |
| Web client | Angular, RxJS, canvas | Decodes telemetry, draws the radar, sends commands |

## Functional requirements

| ID | Requirement | Priority |
| --- | --- | --- |
| FR-01 | The simulator sends telemetry for 1 to 100 drones at 20 Hz each (default 50 drones). | Must |
| FR-02 | The simulator can drop and reorder packets at a configurable rate. | Should |
| FR-03 | The ground station rejects datagrams with the wrong size, version or message type, and counts them. | Must |
| FR-04 | The ground station forwards each accepted packet unchanged to all WebSocket clients. | Must |
| FR-05 | The ground station counts lost and late packets per drone. | Should |
| FR-06 | The web client shows each drone’s position and heading on a radar. | Must |
| FR-07 | Selecting a drone shows its altitude, battery, flags and last update time. | Must |
| FR-08 | The web client marks a drone as stale after 1 second without telemetry. | Should |
| FR-09 | A user can send return-home, hold or resume to a selected drone. | Must |
| FR-10 | Every command ends in a visible result: accepted, rejected or timed out after 2 seconds. | Must |

## Non-functional requirements

These are targets to measure on one development machine.

| ID | Requirement |
| --- | --- |
| NFR-01 | Handle 2,000 packets per second (100 drones at 20 Hz) without loss inside the ground station. |
| NFR-02 | 95% of packets reach the web client within 100 ms on localhost. |
| NFR-03 | The decoder does not allocate memory or copy the datagram into an intermediate buffer. |
| NFR-04 | Each WebSocket session queues at most 256 packets and drops the oldest first. |
| NFR-05 | A slow or disconnected client does not delay other clients. |
| NFR-06 | Malformed input never causes a crash or an out-of-bounds read. |

## Telemetry packet (UDP and WebSocket binary)

Each message is 14 bytes. Bits are numbered from the most significant bit of byte 0, and multi-bit fields are unsigned, most significant bit first.

| Field | Offset | Width | Meaning |
| --- | --- | --- | --- |
| version | 0 | 3 | Always 1 |
| message type | 3 | 5 | 1 = telemetry |
| drone ID | 8 | 10 | 0 to 1023 |
| sequence | 18 | 16 | Per drone, wraps to 0 after 65535 |
| x | 34 | 20 | East of the map origin, in units of 0.1 m |
| y | 54 | 20 | North of the map origin, in units of 0.1 m |
| altitude | 74 | 14 | Metres above ground |
| heading | 88 | 9 | 0 to 359 degrees, clockwise from north |
| battery | 97 | 7 | 0 to 100 percent |
| flags | 104 | 4 | From high to low bit: returning, holding, low battery, fault |
| padding | 108 | 4 | Sent as 0, ignored on receipt |

A packet with a heading above 359 or a battery above 100 is rejected.

**Sequence handling.** Let d be (new − last) modulo 65536. If d is from 1 to 32767, the packet is newer and d − 1 packets are counted as missing. Otherwise it is late or duplicate and does not replace the displayed state. A late packet is still forwarded, so the web client applies the same rule.

**Zero-copy rule.** The C++ view holds a non-owning span over the receive buffer and is valid only until the next receive. Anything kept longer, such as a WebSocket queue entry, is an explicit copy of the 14 bytes. Do not overlay bit-field structs on the buffer.

## Command protocol

### Ground station to drone (TCP)

Each frame is a 2-byte big-endian payload length followed by the payload. The receiver reads exactly 2 bytes, then exactly that many bytes, and closes the connection if the length is not 6.

| Payload field | Size | Values |
| --- | --- | --- |
| kind | 1 byte | 1 = command, 2 = acknowledgement |
| command ID | 2 bytes, big-endian | Assigned by the ground station |
| drone ID | 2 bytes, big-endian | 0 to 1023 |
| code | 1 byte | Command: 1 return home, 2 hold, 3 resume. Acknowledgement: 0 accepted, 1 rejected |

One TCP connection serves all simulated drones. If it drops, pending commands fail and the ground station reconnects. Commands are not retried automatically.

### Web client to ground station (WebSocket text)

```json
{ "requestId": 17, "droneId": 4, "command": "return_home" }
{ "requestId": 17, "status": "accepted" }
```

The first line is a request and the second a response. `command` is `return_home`, `hold` or `resume`. `status` is `accepted`, `rejected` or `timeout`. The ground station maps each request ID to its own command ID and replies only to the client that sent it. The web client must treat text frames as JSON and binary frames as telemetry.

## Concurrency design

- Start with one thread running one `io_context`, which needs no locks.
- When adding threads, give each WebSocket session its own strand.
- Allow only one outstanding write per socket, with a queue behind it.
- Pass data between threads by value, never as a view into a receive buffer.

## Milestones and acceptance criteria

| Milestone | Done when |
| --- | --- |
| 1. Encode and decode | Random values survive 10,000 round trips |
| 2. UDP telemetry | The ground station prints decoded fields from the simulator |
| 3. WebSocket bridge | Two browser tabs receive the same stream |
| 4. Web radar | 50 drones move smoothly and stale drones are marked |
| 5. TCP commands | Return home changes the drone’s movement and shows a result |
| 6. Loss and reordering | With 5% drop configured, the reported loss is close to 5% |
| 7. Threads and benchmarks | NFR-01 and NFR-02 are measured and recorded |
