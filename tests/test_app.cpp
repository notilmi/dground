#include <gtest/gtest.h>

#include "dground/proto/telemetry.hpp"

TEST(ProtoSmoke, VersionIsOne) {
  EXPECT_EQ(dground::proto::kProtocolVersion, 1);
}
