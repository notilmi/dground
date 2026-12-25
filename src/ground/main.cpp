#include <boost/asio/io_context.hpp>
#include <boost/beast/version.hpp>
#include <print>

#include "dground/proto/telemetry.hpp"

int main() {
  boost::asio::io_context io;
  std::println("dground_ground ready (proto v{}, beast {})",
               dground::proto::kProtocolVersion, BOOST_BEAST_VERSION);
  return 0;
}
