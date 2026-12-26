#include <gtest/gtest.h>

#include "dground/proto/sequence.hpp"

namespace {

using namespace dground::proto;

TEST(SequenceTest, FirstPacketAndGaps) {
  const auto first = classify_sequence(std::nullopt, 10);
  EXPECT_EQ(first.status, SequenceStatus::First);
  EXPECT_EQ(first.lost, 0);

  const auto next = classify_sequence(10, 11);
  EXPECT_EQ(next.status, SequenceStatus::Newer);
  EXPECT_EQ(next.lost, 0);

  const auto gap = classify_sequence(10, 14);
  EXPECT_EQ(gap.status, SequenceStatus::Newer);
  EXPECT_EQ(gap.lost, 3); // 11, 12, 13
}

TEST(SequenceTest, WrapAround65535To0) {
  const auto exact_wrap = classify_sequence(65535, 0);
  EXPECT_EQ(exact_wrap.status, SequenceStatus::Newer);
  EXPECT_EQ(exact_wrap.lost, 0);

  const auto gap_across_wrap = classify_sequence(65534, 2);
  EXPECT_EQ(gap_across_wrap.status, SequenceStatus::Newer);
  EXPECT_EQ(gap_across_wrap.lost, 3); // 65535, 0, 1
}

TEST(SequenceTest, DuplicatesAndLatePackets) {
  EXPECT_EQ(classify_sequence(42, 42).status, SequenceStatus::LateOrDuplicate);

  const auto late = classify_sequence(10, 8);
  EXPECT_EQ(late.status, SequenceStatus::LateOrDuplicate);
  EXPECT_EQ(late.lost, 0);

  const auto late_across_wrap = classify_sequence(1, 65535);
  EXPECT_EQ(late_across_wrap.status, SequenceStatus::LateOrDuplicate);
}

TEST(SequenceTest, HalfRangeBoundary) {
  const auto newer_edge = classify_sequence(0, 32767);
  EXPECT_EQ(newer_edge.status, SequenceStatus::Newer);
  EXPECT_EQ(newer_edge.lost, 32766);

  const auto late_edge = classify_sequence(0, 32768);
  EXPECT_EQ(late_edge.status, SequenceStatus::LateOrDuplicate);
}

} // namespace
