#pragma once

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <span>

namespace dground::proto {
    // Reads `width` bits (1..64) starting at `bit_offset`, MSB-first (big-endian bit order).
    //
    // Mental model:
    //   - Wire bits are numbered left-to-right starting at the MSB (bit 7) of byte 0.
    //   - Example: bit_offset = 8 is the MSB of byte 1.
    //   - C++ `>>` shifts toward the LSB (right), so inside any byte:
    //       index from left:  0 1 2 3 4 5 6 7   (bit_idx % 8)
    //       shift right by:   7 6 5 4 3 2 1 0   (7 - (bit_idx % 8))
    //   - Unlike C++ bit-field structs, explicit shifts have zero padding, zero
    //     endianness surprises, and zero strict-aliasing UB.
    constexpr std::uint64_t read_bits(std::span<const std::byte> buf,
                                      std::size_t bit_offset,
                                      std::size_t width) noexcept {
        // Must read at least 1 bit and at most 64 bits (since we return a 64-bit uint64_t).
        assert(width > 0 && width <= 64);
        // Start bit must be inside `buf`, and enough bits must remain (written without `bit_offset + width` overflow).
        assert(bit_offset <= buf.size() * 8 && width <= buf.size() * 8 - bit_offset);

        std::uint64_t value = 0;
        for (std::size_t i = 0; i < width; ++i) {
            const std::size_t bit_idx = bit_offset + i;
            const std::size_t byte_idx = bit_idx / 8; // Which byte in the buffer
            const std::size_t shift = 7 - (bit_idx % 8); // Distance from the right (LSB) of that byte

            const auto byte_val = std::to_integer<std::uint8_t>(buf[byte_idx]);
            const std::uint64_t bit = (byte_val >> shift) & 1U;

            // Push previously read bits left by 1 (multiply by 2) and place the new bit at bit 0.
            value = (value << 1) | bit;
        }
        return value;
    }

    // Writes the lowest `width` bits of `value` into `buf` starting at `bit_offset`, MSB-first.
    //
    // Hint:
    //   - For `i = 0`, we want the *most significant* bit of the `width`-bit field:
    //       src_shift = (width - 1) - i   (e.g., for width=10: 9, 8, ..., 1, 0)
    //   - We clear the target bit first with `&= ~mask` so overwriting an existing
    //     non-zero buffer doesn't leave stale 1-bits behind.
    constexpr void write_bits(std::span<std::byte> buf,
                              std::size_t bit_offset,
                              std::size_t width,
                              std::uint64_t value) noexcept {
        // Must write at least 1 bit and at most 64 bits (since `value` is a 64-bit uint64_t).
        assert(width > 0 && width <= 64);
        // Start bit must be inside `buf`, and enough bits must remain (written without `bit_offset + width` overflow).
        assert(bit_offset <= buf.size() * 8 && width <= buf.size() * 8 - bit_offset);

        for (std::size_t i = 0; i < width; ++i) {
            const std::size_t bit_idx = bit_offset + i;
            const std::size_t byte_idx = bit_idx / 8;
            const std::size_t dst_shift = 7 - (bit_idx % 8);
            const std::size_t src_shift = (width - 1) - i;

            const auto bit = static_cast<std::uint8_t>((value >> src_shift) & 1U);
            const auto mask = static_cast<std::uint8_t>(1U << dst_shift);

            auto byte_val = std::to_integer<std::uint8_t>(buf[byte_idx]);
            byte_val = static_cast<std::uint8_t>((byte_val & ~mask) | (bit << dst_shift));
            buf[byte_idx] = static_cast<std::byte>(byte_val);
        }
    }

    // Big-endian (network byte order) 16-bit helpers for byte-aligned TCP framing.
    constexpr std::uint16_t read_u16_be(std::span<const std::byte> buf,
                                        std::size_t offset) noexcept {
        // Buffer must have at least 2 bytes available starting at `offset`.
        assert(offset + 2 <= buf.size());
        const auto hi = std::to_integer<std::uint16_t>(buf[offset]);
        const auto lo = std::to_integer<std::uint16_t>(buf[offset + 1]);
        return static_cast<std::uint16_t>((hi << 8) | lo);
    }

    constexpr void write_u16_be(std::span<std::byte> buf,
                                std::size_t offset,
                                std::uint16_t value) noexcept {
        // Buffer must have at least 2 bytes available starting at `offset`.
        assert(offset + 2 <= buf.size());
        buf[offset] = static_cast<std::byte>((value >> 8) & 0xFFU);
        buf[offset + 1] = static_cast<std::byte>(value & 0xFFU);
    }
} // namespace dground::proto
