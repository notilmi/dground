#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace dground::proto {
    // Wire format constants from docs/Drone Ground Control Requirements and Specification.md.
    // Total size = 112 bits = 14 bytes.
    inline constexpr std::size_t kTelemetrySize = 14;
    inline constexpr std::uint8_t kProtocolVersion = 1;
    inline constexpr std::uint8_t kMsgTypeTelemetry = 1;

    // Field upper bounds (used for both encode safety and decode validation / FR-03).
    inline constexpr std::uint16_t kMaxDroneId = 1023; // 10 bits: 0..1023
    inline constexpr std::uint32_t kMaxXY = (1U << 20) - 1U; // 20 bits: 0..1,048,575 (units of 0.1 m)
    inline constexpr std::uint16_t kMaxAltitude = (1U << 14) - 1U; // 14 bits: 0..16,383 (metres)
    inline constexpr std::uint16_t kMaxHeading = 359; //  9 bits: 0..359 deg (reject > 359)
    inline constexpr std::uint8_t kMaxBattery = 100; //  7 bits: 0..100 %   (reject > 100)
    inline constexpr std::uint8_t kMaxFlags = 0x0F; //  4 bits

    // Flags bitmask (high to low bit inside the 4-bit flags field).
    namespace TelemetryFlag {
        inline constexpr std::uint8_t kReturning = 1U << 3; // 0b1000
        inline constexpr std::uint8_t kHolding = 1U << 2; // 0b0100
        inline constexpr std::uint8_t kLowBattery = 1U << 1; // 0b0010
        inline constexpr std::uint8_t kFault = 1U << 0; // 0b0001
    } // namespace TelemetryFlag

    // Owning struct used by the simulator when encoding, or by tests when comparing values.
    // Never reinterpret_cast this to/from a byte buffer!
    struct TelemetryData {
        std::uint8_t version = kProtocolVersion;
        std::uint8_t message_type = kMsgTypeTelemetry;
        std::uint16_t drone_id = 0;
        std::uint16_t sequence = 0;
        std::uint32_t x = 0; // East of map origin, in 0.1 m units
        std::uint32_t y = 0; // North of map origin, in 0.1 m units
        std::uint16_t altitude = 0; // Metres above ground
        std::uint16_t heading = 0; // Degrees clockwise from north (0..359)
        std::uint8_t battery = 0; // Percent (0..100)
        std::uint8_t flags = 0; // TelemetryFlag bits (4 bits)

        bool operator==(const TelemetryData &) const = default;
    };

    enum class TelemetryError : std::uint8_t {
        WrongSize,
        InvalidVersion,
        InvalidMessageType,
        InvalidHeading,
        InvalidBattery,
    };

    // Non-owning zero-copy view over a 14-byte receive buffer (NFR-03).
    //
    // Lifetime rule (from spec):
    //   - Valid ONLY until the underlying receive buffer is reused or destroyed.
    //   - To keep a packet longer (e.g., queuing for WebSocket sessions across threads),
    //     explicitly copy the 14 bytes (`std::array<std::byte, kTelemetrySize>`)!
    //
    // Note: There is no public constructor that skips validation—always use `parse()`.
    class TelemetryView {
    public:
        // Validates size, version, message type, heading, and battery.
        // Never allocates and never reads out of bounds on malformed input (NFR-03, NFR-06).
        static std::expected<TelemetryView, TelemetryError>
        parse(std::span<const std::byte> buf) noexcept;

        std::uint8_t version() const noexcept;

        std::uint8_t message_type() const noexcept;

        std::uint16_t drone_id() const noexcept;

        std::uint16_t sequence() const noexcept;

        std::uint32_t x() const noexcept;

        std::uint32_t y() const noexcept;

        std::uint16_t altitude() const noexcept;

        std::uint16_t heading() const noexcept;

        std::uint8_t battery() const noexcept;

        std::uint8_t flags() const noexcept;

        // Materializes an owning copy of all decoded fields.
        TelemetryData to_data() const noexcept;

        // Raw 14 bytes (e.g., for forwarding unchanged to WebSocket clients per FR-04).
        std::span<const std::byte, kTelemetrySize> raw() const noexcept { return buf_; }

    private:
        explicit TelemetryView(std::span<const std::byte, kTelemetrySize> buf) noexcept
            : buf_(buf) {
        }

        std::span<const std::byte, kTelemetrySize> buf_;
    };

    // Encodes `data` into `out` (zeroing padding bits).
    // Returns false if any field exceeds its wire range.
    bool encode_telemetry(const TelemetryData &data,
                          std::span<std::byte, kTelemetrySize> out) noexcept;
} // namespace dground::proto
