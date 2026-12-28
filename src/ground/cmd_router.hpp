#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <string_view>

#include "tcp_cmd_client.hpp"
#include "ws_server.hpp"

namespace dground::ground {

class CmdRouter {
 public:
  using StatsProvider = std::function<std::string()>;

  CmdRouter(WsServer& ws_server,
            TcpCmdClient& tcp_client,
            StatsProvider stats_provider = {});

  void handle_ws_text(std::uint64_t session_id, std::string_view text);
  void handle_tcp_reply(std::uint64_t session_id,
                        std::uint64_t request_id,
                        CommandStatus status);

 private:
  WsServer& ws_server_;
  TcpCmdClient& tcp_client_;
  StatsProvider stats_provider_;
};

}  // namespace dground::ground
