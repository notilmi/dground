#include <gtest/gtest.h>

#include <array>
#include <random>

#include "dground/proto/bit_cursor.hpp"
#include "dground/proto/telemetry.hpp"

namespace {

using namespace dground::proto;

TEST(TelemetryTest, ExactByteLayoutMatchesSpec) {
  // Hand-trace check:
  //   version = 1 (001), type = 1 (00001) -> Byte 0 = 0b0010_0001 = 0x21
  //   drone_id = 707 (0b10_1100_0011)     -> Byte 1 = 0b1011_0000 = 0xB0,
  //                                          top 2 bits of Byte 2 = 0b11
  const TelemetryData data{
      .drone_id = 707,
      .flags = TelemetryFlag::kReturning | TelemetryFlag::kFault,
  };

  std::array<std::byte, kTelemetrySize> buf{};
  ASSERT_TRUE(encode_telemetry(data, buf));

  EXPECT_EQ(static_cast<std::uint8_t>(buf[0]), 0x21);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[1]), 0xB0);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[2]) & 0xC0, 0xC0);
  // Flags occupy bits 104..107 (top nibble of byte 13); padding (108..111) is 0.
  EXPECT_EQ(static_cast<std::uint8_t>(buf[13]), 0x90); // 0b1001_0000
}

TEST(TelemetryTest, TenThousandRandomRoundTrips) {
  std::mt19937 rng(42);
  std::uniform_int_distribution<std::uint32_t> drone_dist(0, kMaxDroneId);
  std::uniform_int_distribution<std::uint32_t> seq_dist(0, 65535);
  std::uniform_int_distribution<std::uint32_t> xy_dist(0, kMaxXY);
  std::uniform_int_distribution<std::uint32_t> alt_dist(0, kMaxAltitude);
  std::uniform_int_distribution<std::uint32_t> hdg_dist(0, kMaxHeading);
  std::uniform_int_distribution<std::uint32_t> bat_dist(0, kMaxBattery);
  std::uniform_int_distribution<std::uint32_t> flg_dist(0, kMaxFlags);

  for (int i = 0; i < 10000; ++i) {
    const TelemetryData original{
        .drone_id = static_cast<std::uint16_t>(drone_dist(rng)),
        .sequence = static_cast<std::uint16_t>(seq_dist(rng)),
        .x = xy_dist(rng),
        .y = xy_dist(rng),
        .altitude = static_cast<std::uint16_t>(alt_dist(rng)),
        .heading = static_cast<std::uint16_t>(hdg_dist(rng)),
        .battery = static_cast<std::uint8_t>(bat_dist(rng)),
        .flags = static_cast<std::uint8_t>(flg_dist(rng)),
    };

    std::array<std::byte, kTelemetrySize> buf{};
    ASSERT_TRUE(encode_telemetry(original, buf));

    const auto parsed = TelemetryView::parse(buf);
    ASSERT_TRUE(parsed.has_value());

    // Zero-copy check: TelemetryView must point directly into `buf` (NFR-03).
    EXPECT_EQ(parsed->raw().data(), buf.data());
    EXPECT_EQ(parsed->to_data(), original);
  }
}

TEST(TelemetryTest, PaddingBitsIgnoredOnReceipt) {
  std::array<std::byte, kTelemetrySize> buf{};
  ASSERT_TRUE(encode_telemetry(TelemetryData{.drone_id = 4, .battery = 88}, buf));

  // Dirty all 4 padding bits (low nibble of byte 13).
  buf[13] = std::byte{static_cast<std::uint8_t>(static_cast<std::uint8_t>(buf[13]) | 0x0F)};

  const auto parsed = TelemetryView::parse(buf);
  ASSERT_TRUE(parsed.has_value());
  EXPECT_EQ(parsed->drone_id(), 4);
  EXPECT_EQ(parsed->battery(), 88);
}

TEST(TelemetryTest, RejectsMalformedInputs) {
  // Wrong size (empty, short, long).
  EXPECT_EQ(TelemetryView::parse({}).error(), TelemetryError::WrongSize);
  std::array<std::byte, 13> short_buf{};
  EXPECT_EQ(TelemetryView::parse(short_buf).error(), TelemetryError::WrongSize);
  std::array<std::byte, 15> long_buf{};
  EXPECT_EQ(TelemetryView::parse(long_buf).error(), TelemetryError::WrongSize);

  std::array<std::byte, kTelemetrySize> valid{};
  ASSERT_TRUE(encode_telemetry(TelemetryData{}, valid));

  // Wrong version (bits 0..2).
  auto bad_ver = valid;
  write_bits(bad_ver, 0, 3, 2);
  EXPECT_EQ(TelemetryView::parse(bad_ver).error(), TelemetryError::InvalidVersion);

  // Wrong message type (bits 3..7).
  auto bad_type = valid;
  write_bits(bad_type, 3, 5, 9);
  EXPECT_EQ(TelemetryView::parse(bad_type).error(), TelemetryError::InvalidMessageType);

  // Heading > 359 (bits 88..96).
  auto bad_hdg = valid;
  write_bits(bad_hdg, 88, 9, 360);
  EXPECT_EQ(TelemetryView::parse(bad_hdg).error(), TelemetryError::InvalidHeading);

  // Battery > 100 (bits 97..103).
  auto bad_bat = valid;
  write_bits(bad_bat, 97, 7, 101);
  EXPECT_EQ(TelemetryView::parse(bad_bat).error(), TelemetryError::InvalidBattery);
}

TEST(TelemetryTest, EncodeRejectsOutOfRangeFields) {
  std::array<std::byte, kTelemetrySize> buf{};
  EXPECT_FALSE(encode_telemetry(TelemetryData{.drone_id = kMaxDroneId + 1}, buf));
  EXPECT_FALSE(encode_telemetry(TelemetryData{.heading = kMaxHeading + 1}, buf));
  EXPECT_FALSE(encode_telemetry(TelemetryData{.battery = kMaxBattery + 1}, buf));
  EXPECT_FALSE(encode_telemetry(TelemetryData{.flags = 0x10}, buf));
}

} // namespace
