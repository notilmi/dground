#include "udp_sender.hpp"

#include <memory>
#include <boost/asio/buffer.hpp>
#include <boost/asio/ip/address.hpp>

namespace dground::sim {

UdpSender::UdpSender(boost::asio::io_context& io, std::string_view host, std::uint16_t port)
    : socket_(io, boost::asio::ip::udp::v4()) {
  boost::system::error_code ec;
  auto addr = boost::asio::ip::make_address(host, ec);
  if (ec) {
    boost::asio::ip::udp::resolver resolver(io);
    auto results = resolver.resolve(boost::asio::ip::udp::v4(), std::string(host),
                                    std::to_string(port));
    target_ = *results.begin();
  } else {
    target_ = boost::asio::ip::udp::endpoint(addr, port);
  }
}

void UdpSender::send_packet(const PacketBytes& packet) {
  auto buf = std::make_shared<PacketBytes>(packet);
  ++sent_count_;
  socket_.async_send_to(
      boost::asio::buffer(*buf), target_,
      [buf](const boost::system::error_code& /*ec*/, std::size_t /*bytes_sent*/) {});
}

}  // namespace dground::sim
