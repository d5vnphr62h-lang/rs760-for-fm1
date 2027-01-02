import test from 'node:test';
import assert from 'node:assert/strict';
import { S760PlaybackGuard } from '../web/s760-playback-guard.js';

const tick = () => new Promise(resolve => setImmediate(resolve));

test('pointer release invalidates a pending asynchronous Note On', async () => {
  const guard = new S760PlaybackGuard();
  const request = guard.begin(7);
  let createVoice = false;
  const pending = (async () => {
    await tick();
    if (!guard.isCurrent(request)) return 'stale';
    createVoice = true;
    return 'started';
  })();

  assert.equal(guard.release(7), null);
  assert.equal(await pending, 'stale');
  assert.equal(createVoice, false);
});

test('a voice is released only by the pointer request that owns it', () => {
  const guard = new S760PlaybackGuard();
  const voiceA = { id: 'A' };
  const voiceB = { id: 'B' };
  const a = guard.begin(1);
  const b = guard.begin(2);
  assert.equal(guard.attachVoice(a, voiceA), true);
  assert.equal(guard.attachVoice(b, voiceB), true);
  assert.equal(guard.release(2), voiceB);
  assert.equal(guard.release(1), voiceA);
  assert.equal(guard.release(1), null);
});

test('source replacement invalidates pending work from the previous epoch', () => {
  const guard = new S760PlaybackGuard();
  const request = guard.begin(4);
  const oldEpoch = request.epoch;
  guard.invalidate();
  assert.notEqual(guard.epoch, oldEpoch);
  assert.equal(guard.isCurrent(request), false);
  assert.equal(guard.attachVoice(request, { id: 'stale' }), false);
  assert.equal(guard.release(4), null);
});

test('STOP invalidates all outstanding pointer requests', () => {
  const guard = new S760PlaybackGuard();
  const first = guard.begin(1);
  const second = guard.begin(2);
  guard.invalidate();
  assert.equal(guard.isCurrent(first), false);
  assert.equal(guard.isCurrent(second), false);
  assert.equal(guard.requests.size, 0);
});

test('a later pointer request does not revive a released request', () => {
  const guard = new S760PlaybackGuard();
  const oldRequest = guard.begin(9);
  guard.release(9);
  const newRequest = guard.begin(9);
  assert.equal(guard.isCurrent(oldRequest), false);
  assert.equal(guard.isCurrent(newRequest), true);
});
