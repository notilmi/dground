export type SequenceStatus = 'first' | 'newer' | 'late_or_duplicate';

export interface SequenceResult {
  status: SequenceStatus;
  lost: number;
}

export function classifySequence(
  last: number | undefined,
  incoming: number
): SequenceResult {
  if (last === undefined) {
    return { status: 'first', lost: 0 };
  }

  const d = (incoming - last) & 0xffff;
  if (d >= 1 && d <= 32767) {
    return { status: 'newer', lost: d - 1 };
  }
  return { status: 'late_or_duplicate', lost: 0 };
}
