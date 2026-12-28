export const TELEMETRY_SIZE = 14;
export const PROTOCOL_VERSION = 1;
export const MSG_TYPE_TELEMETRY = 1;
export const MAX_HEADING = 359;
export const MAX_BATTERY = 100;

export const TelemetryFlag = {
  Returning: 1 << 3,
  Holding: 1 << 2,
  LowBattery: 1 << 1,
  Fault: 1 << 0,
} as const;

export interface TelemetryPacket {
  version: number;
  messageType: number;
  droneId: number;
  sequence: number;
  x: number;
  y: number;
  altitude: number;
  heading: number;
  battery: number;
  flags: number;
}

export type TelemetryDecodeError =
  | 'wrong_size'
  | 'invalid_version'
  | 'invalid_message_type'
  | 'invalid_heading'
  | 'invalid_battery';

export type DecodeResult =
  | { ok: true; value: TelemetryPacket }
  | { ok: false; error: TelemetryDecodeError };

function readBits(view: DataView, bitOffset: number, bitWidth: number): number {
  let result = 0;
  let remaining = bitWidth;
  let cursor = bitOffset;

  while (remaining > 0) {
    const byteIdx = cursor >>> 3;
    const bitInByte = cursor & 7;
    const avail = 8 - bitInByte;
    const take = remaining < avail ? remaining : avail;
    const shift = avail - take;
    const mask = (1 << take) - 1;
    const chunk = (view.getUint8(byteIdx) >>> shift) & mask;
    result = result * (1 << take) + chunk;
    cursor += take;
    remaining -= take;
  }

  return result;
}

export function decodeTelemetry(buffer: ArrayBuffer | Uint8Array): DecodeResult {
  const bytes =
    buffer instanceof Uint8Array
      ? buffer
      : new Uint8Array(buffer);

  if (bytes.byteLength !== TELEMETRY_SIZE) {
    return { ok: false, error: 'wrong_size' };
  }

  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);

  const version = readBits(view, 0, 3);
  if (version !== PROTOCOL_VERSION) {
    return { ok: false, error: 'invalid_version' };
  }

  const messageType = readBits(view, 3, 5);
  if (messageType !== MSG_TYPE_TELEMETRY) {
    return { ok: false, error: 'invalid_message_type' };
  }

  const droneId = readBits(view, 8, 10);
  const sequence = readBits(view, 18, 16);
  const x = readBits(view, 34, 20);
  const y = readBits(view, 54, 20);
  const altitude = readBits(view, 74, 14);

  const heading = readBits(view, 88, 9);
  if (heading > MAX_HEADING) {
    return { ok: false, error: 'invalid_heading' };
  }

  const battery = readBits(view, 97, 7);
  if (battery > MAX_BATTERY) {
    return { ok: false, error: 'invalid_battery' };
  }

  const flags = readBits(view, 104, 4);

  return {
    ok: true,
    value: {
      version,
      messageType,
      droneId,
      sequence,
      x,
      y,
      altitude,
      heading,
      battery,
      flags,
    },
  };
}
