#include <boost/asio/io_context.hpp>
#include <print>

#include "dground/proto/telemetry.hpp"

int main() {
  boost::asio::io_context io;
  std::println("dground_sim ready (proto v{})", dground::proto::kProtocolVersion);
  return 0;
}
