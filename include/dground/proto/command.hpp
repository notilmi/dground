#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>

namespace dground::proto {
    // TCP command/ACK frame format:
    //   [ 2-byte big-endian length (= 6) ] [ 6-byte payload ]
    // Payload layout:
    //   byte 0:    kind       (1 = command, 2 = acknowledgement)
    //   bytes 1-2: command_id (big-endian uint16)
    //   bytes 3-4: drone_id   (big-endian uint16, 0..1023)
    //   byte 5:    code       (cmd: 1 return_home, 2 hold, 3 resume; ack: 0 accepted, 1 rejected)
    inline constexpr std::size_t kCommandLengthHeaderSize = 2;
    inline constexpr std::size_t kCommandPayloadSize = 6;
    inline constexpr std::size_t kCommandFrameTotalSize =
            kCommandLengthHeaderSize + kCommandPayloadSize;

    enum class CommandKind : std::uint8_t {
        Command = 1,
        Ack = 2,
    };

    enum class CommandCode : std::uint8_t {
        ReturnHome = 1,
        Hold = 2,
        Resume = 3,
    };

    enum class AckCode : std::uint8_t {
        Accepted = 0,
        Rejected = 1,
    };

    struct CommandPayload {
        CommandKind kind = CommandKind::Command;
        std::uint16_t command_id = 0;
        std::uint16_t drone_id = 0;
        std::uint8_t code = 0; // Cast to/from CommandCode or AckCode depending on `kind`

        bool operator==(const CommandPayload &) const = default;
    };

    enum class CommandError : std::uint8_t {
        WrongSize,
        InvalidLength,
        InvalidKind,
        InvalidDroneId,
        InvalidCode,
    };

    // Encodes a 2-byte length prefix (6) followed by the 6-byte payload into `out`.
    bool encode_command_frame(const CommandPayload &payload,
                              std::span<std::byte, kCommandFrameTotalSize> out) noexcept;

    // Step 1 of TCP framing: read the 2-byte header and verify it equals 6.
    // Spec: receiver closes the TCP connection if length != 6.
    std::expected<std::uint16_t, CommandError>
    decode_command_length(std::span<const std::byte> header) noexcept;

    // Step 2 of TCP framing: decode and validate the 6-byte payload.
    std::expected<CommandPayload, CommandError>
    decode_command_payload(std::span<const std::byte> payload) noexcept;
} // namespace dground::proto
