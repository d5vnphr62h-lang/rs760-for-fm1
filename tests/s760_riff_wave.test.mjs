import test from 'node:test';
import assert from 'node:assert/strict';
import { parseRiffWave, RiffWaveError } from '../tests/helpers/s760-riff-wave.js';

function chunk(id, payload) {
  const pad = payload.length & 1 ? Buffer.from([0]) : Buffer.alloc(0);
  const head = Buffer.alloc(8); head.write(id, 0, 4, 'ascii'); head.writeUInt32LE(payload.length, 4);
  return Buffer.concat([head, payload, pad]);
}
function wav(chunks) {
  const body = Buffer.concat([Buffer.from('WAVE'), ...chunks]);
  const head = Buffer.alloc(8); head.write('RIFF'); head.writeUInt32LE(body.length, 4);
  return Buffer.concat([head, body]);
}
function fmt() {
  const b = Buffer.alloc(16); b.writeUInt16LE(1,0); b.writeUInt16LE(1,2);
  b.writeUInt32LE(44100,4); b.writeUInt32LE(88200,8); b.writeUInt16LE(2,12); b.writeUInt16LE(16,14);
  return b;
}
test('finds data after an intervening smpl chunk', () => {
  const smpl = Buffer.alloc(36); smpl.writeUInt32LE(1,28); // one loop record
  const loop = Buffer.alloc(24); loop.writeUInt32LE(512,8); loop.writeUInt32LE(1024,12);
  const parsed = parseRiffWave(wav([chunk('fmt ',fmt()),chunk('smpl',Buffer.concat([smpl,loop])),chunk('data',Buffer.alloc(8))]));
  assert.equal(parsed.dataOffset, 12 + 24 + 68 + 8);
  assert.equal(parsed.frames, 4);
  assert.equal(parsed.sampler[0].loopCountMatchesChunk, true);
  assert.deepEqual(parsed.warnings, []);
});
test('reports inconsistent sampler loop count without hiding PCM', () => {
  const smpl = Buffer.alloc(60); // chunk carries a loop record but count is zero
  const parsed = parseRiffWave(wav([chunk('fmt ',fmt()),chunk('smpl',smpl),chunk('data',Buffer.alloc(8))]));
  assert.equal(parsed.frames, 4);
  assert.equal(parsed.sampler[0].loopCount, 0);
  assert.match(parsed.warnings[0], /expected 36/);
});
test('rejects truncated chunks and RIFF length mismatch', () => {
  const good = wav([chunk('fmt ',fmt()),chunk('data',Buffer.alloc(8))]);
  const truncated = Buffer.from(good); truncated.writeUInt32LE(0xffffffff,16);
  assert.throws(() => parseRiffWave(truncated), RiffWaveError);
  const wrongSize = Buffer.from(good); wrongSize.writeUInt32LE(1,4);
  assert.throws(() => parseRiffWave(wrongSize), /RIFF size/);
});
test('honours odd-byte chunk padding', () => {
  const parsed = parseRiffWave(wav([chunk('JUNK',Buffer.from([1,2,3])),chunk('fmt ',fmt()),chunk('data',Buffer.alloc(2))]));
  assert.equal(parsed.dataOffset, 12 + 12 + 24 + 8);
});

test('reports a smpl loop that runs past the PCM frames', () => {
  const u32 = (...v) => { const b = Buffer.alloc(v.length * 4); v.forEach((x, i) => b.writeUInt32LE(x, i * 4)); return b; };
  const chunk = (id, body) => Buffer.concat([Buffer.from(id), u32(body.length), body]);
  const fmt = Buffer.alloc(16);
  [1, 1].forEach((x, i) => fmt.writeUInt16LE(x, i * 2));
  fmt.writeUInt32LE(22050, 4); fmt.writeUInt32LE(44100, 8); fmt.writeUInt16LE(2, 12); fmt.writeUInt16LE(16, 14);
  const body = Buffer.concat([Buffer.from('WAVE'), chunk('fmt ', fmt),
    chunk('smpl', u32(0, 0, 45351, 60, 0, 0, 0, 1, 0, 0, 0, 5, 99, 0, 0)), chunk('data', Buffer.alloc(16))]);
  const parsed = parseRiffWave(chunk('RIFF', body));
  assert.deepEqual(parsed.warnings, ['smpl[0] loop 5..99 is outside the 8 frames']);
});
