export type DroneCommandName = 'return_home' | 'hold' | 'resume';

export type CommandReplyStatus = 'accepted' | 'rejected' | 'timeout';

export interface CommandRequest {
  requestId: number;
  droneId: number;
  command: DroneCommandName;
}

export interface CommandReply {
  requestId: number;
  status: CommandReplyStatus;
}

export interface GroundStatsReply {
  type: 'stats';
  accepted: number;
  rejected: number;
  lost: number;
  late: number;
}
