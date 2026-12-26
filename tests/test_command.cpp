#include <gtest/gtest.h>

#include <array>
#include <span>

#include "dground/proto/command.hpp"

namespace {

using namespace dground::proto;

TEST(CommandFrameTest, RoundTripCommandAndAck) {
  const CommandPayload cmd{
      .kind = CommandKind::Command,
      .command_id = 0x1234,
      .drone_id = 1023,
      .code = static_cast<std::uint8_t>(CommandCode::ReturnHome),
  };

  std::array<std::byte, kCommandFrameTotalSize> buf{};
  ASSERT_TRUE(encode_command_frame(cmd, buf));

  // Verify big-endian wire bytes:
  // [00, 06] len=6, [01] command, [12, 34] cmd_id, [03, FF] drone_id=1023, [01] return_home
  EXPECT_EQ(static_cast<std::uint8_t>(buf[0]), 0x00);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[1]), 0x06);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[2]), 0x01);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[3]), 0x12);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[4]), 0x34);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[5]), 0x03);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[6]), 0xFF);
  EXPECT_EQ(static_cast<std::uint8_t>(buf[7]), 0x01);

  const auto len = decode_command_length(std::span<const std::byte>{buf}.subspan(0, 2));
  ASSERT_TRUE(len.has_value());
  EXPECT_EQ(*len, kCommandPayloadSize);

  const auto decoded = decode_command_payload(std::span<const std::byte>{buf}.subspan(2, 6));
  ASSERT_TRUE(decoded.has_value());
  EXPECT_EQ(*decoded, cmd);

  const CommandPayload ack{
      .kind = CommandKind::Ack,
      .command_id = 0x1234,
      .drone_id = 4,
      .code = static_cast<std::uint8_t>(AckCode::Rejected),
  };
  ASSERT_TRUE(encode_command_frame(ack, buf));
  const auto decoded_ack = decode_command_payload(std::span<const std::byte>{buf}.subspan(2, 6));
  ASSERT_TRUE(decoded_ack.has_value());
  EXPECT_EQ(*decoded_ack, ack);
}

TEST(CommandFrameTest, RejectsInvalidLengthAndFields) {
  std::array<std::byte, 2> bad_len{std::byte{0x00}, std::byte{0x05}};
  EXPECT_EQ(decode_command_length(bad_len).error(), CommandError::InvalidLength);

  std::array<std::byte, 1> short_len{std::byte{0x00}};
  EXPECT_EQ(decode_command_length(short_len).error(), CommandError::WrongSize);

  std::array<std::byte, 5> short_payload{};
  EXPECT_EQ(decode_command_payload(short_payload).error(), CommandError::WrongSize);

  std::array<std::byte, kCommandFrameTotalSize> buf{};
  EXPECT_FALSE(encode_command_frame(
      CommandPayload{.kind = CommandKind::Command, .drone_id = 1024, .code = 1}, buf));
  EXPECT_FALSE(encode_command_frame(
      CommandPayload{.kind = CommandKind::Command, .drone_id = 1, .code = 0}, buf));
  EXPECT_FALSE(encode_command_frame(
      CommandPayload{.kind = CommandKind::Ack, .drone_id = 1, .code = 2}, buf));
}

} // namespace
