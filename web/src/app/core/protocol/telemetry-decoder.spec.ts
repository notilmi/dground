import { describe, expect, it } from 'vitest';
import { decodeTelemetry, TELEMETRY_SIZE, TelemetryFlag } from './telemetry-decoder';

function encodeTestTelemetry(fields: {
  version?: number;
  messageType?: number;
  droneId: number;
  sequence: number;
  x: number;
  y: number;
  altitude: number;
  heading: number;
  battery: number;
  flags: number;
  padding?: number;
}): Uint8Array {
  const out = new Uint8Array(TELEMETRY_SIZE);
  const writeBits = (bitOffset: number, bitWidth: number, value: number) => {
    let remaining = bitWidth;
    let cursor = bitOffset;
    while (remaining > 0) {
      const byteIdx = cursor >>> 3;
      const bitInByte = cursor & 7;
      const avail = 8 - bitInByte;
      const take = remaining < avail ? remaining : avail;
      const shift = avail - take;
      const valShift = remaining - take;
      const mask = (1 << take) - 1;
      const chunk = Math.floor(value / 2 ** valShift) & mask;
      out[byteIdx] = (out[byteIdx] & ~(mask << shift)) | (chunk << shift);
      cursor += take;
      remaining -= take;
    }
  };

  writeBits(0, 3, fields.version ?? 1);
  writeBits(3, 5, fields.messageType ?? 1);
  writeBits(8, 10, fields.droneId);
  writeBits(18, 16, fields.sequence);
  writeBits(34, 20, fields.x);
  writeBits(54, 20, fields.y);
  writeBits(74, 14, fields.altitude);
  writeBits(88, 9, fields.heading);
  writeBits(97, 7, fields.battery);
  writeBits(104, 4, fields.flags);
  writeBits(108, 4, fields.padding ?? 0);
  return out;
}

describe('decodeTelemetry', () => {
  it('decodes exact MSB-first byte layout matching C++ spec', () => {
    // version=1 (001), msgType=1 (00001) => byte 0 = 0b001_00001 = 0x21
    // droneId=707 (0b1011000011) => byte 1 = 0xB0, top 2 bits of byte 2 = 11 (0xC0)
    const raw = encodeTestTelemetry({
      droneId: 707,
      sequence: 0x1234,
      x: 1048575,
      y: 5000,
      altitude: 16383,
      heading: 359,
      battery: 100,
      flags: TelemetryFlag.Returning | TelemetryFlag.LowBattery,
      padding: 0b1010,
    });

    expect(raw[0]).toBe(0x21);
    expect(raw[1]).toBe(0xb0);
    expect(raw[2] & 0xc0).toBe(0xc0);

    const res = decodeTelemetry(raw);
    expect(res.ok).toBe(true);
    if (!res.ok) return;
    expect(res.value).toEqual({
      version: 1,
      messageType: 1,
      droneId: 707,
      sequence: 0x1234,
      x: 1048575,
      y: 5000,
      altitude: 16383,
      heading: 359,
      battery: 100,
      flags: TelemetryFlag.Returning | TelemetryFlag.LowBattery,
    });
  });

  it('rejects wrong size, version, messageType, heading > 359, and battery > 100', () => {
    expect(decodeTelemetry(new Uint8Array(13))).toEqual({ ok: false, error: 'wrong_size' });
    expect(decodeTelemetry(new Uint8Array(15))).toEqual({ ok: false, error: 'wrong_size' });

    const badVer = encodeTestTelemetry({
      version: 2,
      droneId: 1,
      sequence: 1,
      x: 0,
      y: 0,
      altitude: 0,
      heading: 0,
      battery: 50,
      flags: 0,
    });
    expect(decodeTelemetry(badVer)).toEqual({ ok: false, error: 'invalid_version' });

    const badType = encodeTestTelemetry({
      messageType: 2,
      droneId: 1,
      sequence: 1,
      x: 0,
      y: 0,
      altitude: 0,
      heading: 0,
      battery: 50,
      flags: 0,
    });
    expect(decodeTelemetry(badType)).toEqual({ ok: false, error: 'invalid_message_type' });

    const badHeading = encodeTestTelemetry({
      droneId: 1,
      sequence: 1,
      x: 0,
      y: 0,
      altitude: 0,
      heading: 360,
      battery: 50,
      flags: 0,
    });
    expect(decodeTelemetry(badHeading)).toEqual({ ok: false, error: 'invalid_heading' });

    const badBattery = encodeTestTelemetry({
      droneId: 1,
      sequence: 1,
      x: 0,
      y: 0,
      altitude: 0,
      heading: 90,
      battery: 101,
      flags: 0,
    });
    expect(decodeTelemetry(badBattery)).toEqual({ ok: false, error: 'invalid_battery' });
  });
});
