#include "dground/proto/command.hpp"

#include "dground/proto/bit_cursor.hpp"
#include "dground/proto/telemetry.hpp"

namespace dground::proto {
    namespace {
        bool is_valid_code(CommandKind kind, std::uint8_t code) noexcept {
            if (kind == CommandKind::Command) {
                return code >= static_cast<std::uint8_t>(CommandCode::ReturnHome) &&
                       code <= static_cast<std::uint8_t>(CommandCode::Resume);
            }
            if (kind == CommandKind::Ack) {
                return code == static_cast<std::uint8_t>(AckCode::Accepted) ||
                       code == static_cast<std::uint8_t>(AckCode::Rejected);
            }
            return false;
        }
    } // namespace

    bool encode_command_frame(const CommandPayload &payload,
                              std::span<std::byte, kCommandFrameTotalSize> out) noexcept {
        if (payload.drone_id > kMaxDroneId || !is_valid_code(payload.kind, payload.code)) {
            return false;
        }

        // Bytes 0-1: big-endian payload length (always 6).
        write_u16_be(out, 0, static_cast<std::uint16_t>(kCommandPayloadSize));

        // Bytes 2-7: 6-byte payload.
        out[2] = static_cast<std::byte>(payload.kind);
        write_u16_be(out, 3, payload.command_id);
        write_u16_be(out, 5, payload.drone_id);
        out[7] = static_cast<std::byte>(payload.code);
        return true;
    }

    std::expected<std::uint16_t, CommandError>
    decode_command_length(std::span<const std::byte> header) noexcept {
        if (header.size() != kCommandLengthHeaderSize) {
            return std::unexpected(CommandError::WrongSize);
        }
        const std::uint16_t length = read_u16_be(header, 0);
        if (length != kCommandPayloadSize) {
            return std::unexpected(CommandError::InvalidLength);
        }
        return length;
    }

    std::expected<CommandPayload, CommandError>
    decode_command_payload(std::span<const std::byte> payload) noexcept {
        if (payload.size() != kCommandPayloadSize) {
            return std::unexpected(CommandError::WrongSize);
        }

        const auto raw_kind = std::to_integer<std::uint8_t>(payload[0]);
        if (raw_kind != static_cast<std::uint8_t>(CommandKind::Command) &&
            raw_kind != static_cast<std::uint8_t>(CommandKind::Ack)) {
            return std::unexpected(CommandError::InvalidKind);
        }

        const auto kind = static_cast<CommandKind>(raw_kind);
        const std::uint16_t command_id = read_u16_be(payload, 1);
        const std::uint16_t drone_id = read_u16_be(payload, 3);
        const auto code = std::to_integer<std::uint8_t>(payload[5]);

        if (drone_id > kMaxDroneId) {
            return std::unexpected(CommandError::InvalidDroneId);
        }
        if (!is_valid_code(kind, code)) {
            return std::unexpected(CommandError::InvalidCode);
        }

        return CommandPayload{
            .kind = kind,
            .command_id = command_id,
            .drone_id = drone_id,
            .code = code,
        };
    }
} // namespace dground::proto
