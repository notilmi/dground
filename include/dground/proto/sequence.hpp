#pragma once

#include <cstdint>
#include <optional>

namespace dground::proto {
    enum class SequenceStatus : std::uint8_t {
        First, // First packet seen for this drone
        Newer, // d in [1, 32767]: advances last sequence, `lost = d - 1`
        LateOrDuplicate, // d == 0 or d >= 32768: do not replace displayed state
    };

    struct SequenceResult {
        SequenceStatus status = SequenceStatus::First;
        std::uint16_t lost = 0;
    };

    // RFC-style wrap-around comparison (spec: "Sequence handling"):
    //   d = (incoming - last) mod 65536
    //
    // Hint:
    //   - Unsigned 16-bit subtraction in C++ is guaranteed to wrap modulo 65536.
    //   - Example wrap-around: last = 65534, incoming = 1
    //       static_cast<uint16_t>(1 - 65534) == 3  (2 packets lost: 65535 and 0).
    //   - Example duplicate:   last = 10, incoming = 10  -> d = 0     (LateOrDuplicate)
    //   - Example late packet: last = 10, incoming = 8   -> d = 65534 (LateOrDuplicate)
    constexpr SequenceResult classify_sequence(std::optional<std::uint16_t> last,
                                               std::uint16_t incoming) noexcept {
        if (!last.has_value()) {
            return {SequenceStatus::First, 0};
        }

        const auto d = static_cast<std::uint16_t>(incoming - *last);
        if (d >= 1 && d <= 32767) {
            return {SequenceStatus::Newer, static_cast<std::uint16_t>(d - 1)};
        }
        return {SequenceStatus::LateOrDuplicate, 0};
    }
} // namespace dground::proto
