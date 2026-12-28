#include "cmd_router.hpp"

#include <optional>
#include <utility>

#include <boost/json.hpp>

#include "dground/proto/command.hpp"
#include "dground/proto/telemetry.hpp"

namespace dground::ground {

namespace {

std::optional<proto::CommandCode> parse_command(std::string_view cmd) noexcept {
  if (cmd == "return_home") return proto::CommandCode::ReturnHome;
  if (cmd == "hold") return proto::CommandCode::Hold;
  if (cmd == "resume") return proto::CommandCode::Resume;
  return std::nullopt;
}

std::string_view status_to_string(CommandStatus status) noexcept {
  switch (status) {
    case CommandStatus::Accepted:
      return "accepted";
    case CommandStatus::Rejected:
      return "rejected";
    case CommandStatus::Timeout:
      return "timeout";
  }
  return "rejected";
}

std::string format_reply(std::uint64_t request_id, CommandStatus status) {
  boost::json::object obj;
  obj["requestId"] = request_id;
  obj["status"] = status_to_string(status);
  return boost::json::serialize(obj);
}

}  // namespace

CmdRouter::CmdRouter(WsServer& ws_server,
                     TcpCmdClient& tcp_client,
                     StatsProvider stats_provider)
    : ws_server_(ws_server),
      tcp_client_(tcp_client),
      stats_provider_(std::move(stats_provider)) {}

void CmdRouter::handle_ws_text(std::uint64_t session_id, std::string_view text) {
  boost::system::error_code ec;
  auto val = boost::json::parse(text, ec);
  if (ec || !val.is_object()) {
    return;
  }

  const auto& obj = val.as_object();
  if (auto* type_val = obj.if_contains("type");
      type_val && type_val->is_string() && type_val->as_string() == "stats") {
    if (stats_provider_) {
      ws_server_.send_text(session_id, stats_provider_());
    }
    return;
  }

  const auto* req_val = obj.if_contains("requestId");
  if (!req_val || (!req_val->is_int64() && !req_val->is_uint64())) {
    return;
  }
  const std::uint64_t request_id =
      req_val->is_uint64() ? req_val->as_uint64()
                           : static_cast<std::uint64_t>(req_val->as_int64());

  const auto* drone_val = obj.if_contains("droneId");
  const auto* cmd_val = obj.if_contains("command");
  if (!drone_val || (!drone_val->is_int64() && !drone_val->is_uint64()) ||
      !cmd_val || !cmd_val->is_string()) {
    ws_server_.send_text(session_id, format_reply(request_id, CommandStatus::Rejected));
    return;
  }

  const std::int64_t drone_raw =
      drone_val->is_int64() ? drone_val->as_int64()
                            : static_cast<std::int64_t>(drone_val->as_uint64());
  const auto code = parse_command(cmd_val->as_string());
  if (drone_raw < 0 || drone_raw > proto::kMaxDroneId || !code.has_value()) {
    ws_server_.send_text(session_id, format_reply(request_id, CommandStatus::Rejected));
    return;
  }

  tcp_client_.send_command(session_id, request_id,
                           static_cast<std::uint16_t>(drone_raw), *code);
}

void CmdRouter::handle_tcp_reply(std::uint64_t session_id,
                                 std::uint64_t request_id,
                                 CommandStatus status) {
  ws_server_.send_text(session_id, format_reply(request_id, status));
}

}  // namespace dground::ground
