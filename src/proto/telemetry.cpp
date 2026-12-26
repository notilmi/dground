#include "dground/proto/telemetry.hpp"

#include <algorithm>
#include <cstddef>

#include "dground/proto/bit_cursor.hpp"

namespace dground::proto {
namespace {

// Single table of (bit_offset, width) matching the spec packet layout.
// Sum of all widths = 3+5+10+16+20+20+14+9+7+4+4 = 112 bits = 14 bytes.
struct BitField {
  std::size_t offset;
  std::size_t width;
};

inline constexpr BitField kVersionField{0, 3};
inline constexpr BitField kMsgTypeField{3, 5};
inline constexpr BitField kDroneIdField{8, 10};
inline constexpr BitField kSequenceField{18, 16};
inline constexpr BitField kXField{34, 20};
inline constexpr BitField kYField{54, 20};
inline constexpr BitField kAltitudeField{74, 14};
inline constexpr BitField kHeadingField{88, 9};
inline constexpr BitField kBatteryField{97, 7};
inline constexpr BitField kFlagsField{104, 4};
// Bits 108..111 (4 bits) are padding: written as 0, ignored on receipt.

static_assert(kFlagsField.offset + kFlagsField.width + 4 == kTelemetrySize * 8,
              "Telemetry bit layout must total exactly 14 bytes (112 bits)");

} // namespace

std::expected<TelemetryView, TelemetryError>
TelemetryView::parse(std::span<const std::byte> buf) noexcept {
  // Check exact size FIRST so every subsequent read_bits call is guaranteed in-bounds (NFR-06).
  if (buf.size() != kTelemetrySize) {
    return std::unexpected(TelemetryError::WrongSize);
  }

  TelemetryView view{std::span<const std::byte, kTelemetrySize>{buf.data(), kTelemetrySize}};

  if (view.version() != kProtocolVersion) {
    return std::unexpected(TelemetryError::InvalidVersion);
  }
  if (view.message_type() != kMsgTypeTelemetry) {
    return std::unexpected(TelemetryError::InvalidMessageType);
  }
  if (view.heading() > kMaxHeading) {
    return std::unexpected(TelemetryError::InvalidHeading);
  }
  if (view.battery() > kMaxBattery) {
    return std::unexpected(TelemetryError::InvalidBattery);
  }

  return view;
}

std::uint8_t TelemetryView::version() const noexcept {
  return static_cast<std::uint8_t>(read_bits(buf_, kVersionField.offset, kVersionField.width));
}

std::uint8_t TelemetryView::message_type() const noexcept {
  return static_cast<std::uint8_t>(read_bits(buf_, kMsgTypeField.offset, kMsgTypeField.width));
}

std::uint16_t TelemetryView::drone_id() const noexcept {
  return static_cast<std::uint16_t>(read_bits(buf_, kDroneIdField.offset, kDroneIdField.width));
}

std::uint16_t TelemetryView::sequence() const noexcept {
  return static_cast<std::uint16_t>(read_bits(buf_, kSequenceField.offset, kSequenceField.width));
}

std::uint32_t TelemetryView::x() const noexcept {
  return static_cast<std::uint32_t>(read_bits(buf_, kXField.offset, kXField.width));
}

std::uint32_t TelemetryView::y() const noexcept {
  return static_cast<std::uint32_t>(read_bits(buf_, kYField.offset, kYField.width));
}

std::uint16_t TelemetryView::altitude() const noexcept {
  return static_cast<std::uint16_t>(read_bits(buf_, kAltitudeField.offset, kAltitudeField.width));
}

std::uint16_t TelemetryView::heading() const noexcept {
  return static_cast<std::uint16_t>(read_bits(buf_, kHeadingField.offset, kHeadingField.width));
}

std::uint8_t TelemetryView::battery() const noexcept {
  return static_cast<std::uint8_t>(read_bits(buf_, kBatteryField.offset, kBatteryField.width));
}

std::uint8_t TelemetryView::flags() const noexcept {
  return static_cast<std::uint8_t>(read_bits(buf_, kFlagsField.offset, kFlagsField.width));
}

TelemetryData TelemetryView::to_data() const noexcept {
  return TelemetryData{
      .version = version(),
      .message_type = message_type(),
      .drone_id = drone_id(),
      .sequence = sequence(),
      .x = x(),
      .y = y(),
      .altitude = altitude(),
      .heading = heading(),
      .battery = battery(),
      .flags = flags(),
  };
}

bool encode_telemetry(const TelemetryData& data,
                      std::span<std::byte, kTelemetrySize> out) noexcept {
  // Reject values that would silently truncate or violate the wire spec.
  if (data.version != kProtocolVersion ||
      data.message_type != kMsgTypeTelemetry ||
      data.drone_id > kMaxDroneId ||
      data.x > kMaxXY ||
      data.y > kMaxXY ||
      data.altitude > kMaxAltitude ||
      data.heading > kMaxHeading ||
      data.battery > kMaxBattery ||
      data.flags > kMaxFlags) {
    return false;
  }

  // Zeroing guarantees the 4 trailing padding bits are always sent as 0.
  std::ranges::fill(out, std::byte{0});

  write_bits(out, kVersionField.offset, kVersionField.width, data.version);
  write_bits(out, kMsgTypeField.offset, kMsgTypeField.width, data.message_type);
  write_bits(out, kDroneIdField.offset, kDroneIdField.width, data.drone_id);
  write_bits(out, kSequenceField.offset, kSequenceField.width, data.sequence);
  write_bits(out, kXField.offset, kXField.width, data.x);
  write_bits(out, kYField.offset, kYField.width, data.y);
  write_bits(out, kAltitudeField.offset, kAltitudeField.width, data.altitude);
  write_bits(out, kHeadingField.offset, kHeadingField.width, data.heading);
  write_bits(out, kBatteryField.offset, kBatteryField.width, data.battery);
  write_bits(out, kFlagsField.offset, kFlagsField.width, data.flags);
  return true;
}

} // namespace dground::proto
