import { describe, expect, it } from 'vitest';
import { classifySequence } from './sequence';

describe('classifySequence', () => {
  it('handles first packet and gaps', () => {
    expect(classifySequence(undefined, 10)).toEqual({ status: 'first', lost: 0 });
    expect(classifySequence(10, 11)).toEqual({ status: 'newer', lost: 0 });
    expect(classifySequence(10, 14)).toEqual({ status: 'newer', lost: 3 });
  });

  it('handles 16-bit wrap-around from 65534 to 1', () => {
    expect(classifySequence(65534, 1)).toEqual({ status: 'newer', lost: 2 });
    expect(classifySequence(65535, 0)).toEqual({ status: 'newer', lost: 0 });
  });

  it('identifies duplicates and late packets', () => {
    expect(classifySequence(10, 10)).toEqual({ status: 'late_or_duplicate', lost: 0 });
    expect(classifySequence(10, 8)).toEqual({ status: 'late_or_duplicate', lost: 0 });
    expect(classifySequence(1, 65534)).toEqual({ status: 'late_or_duplicate', lost: 0 });
  });
});
