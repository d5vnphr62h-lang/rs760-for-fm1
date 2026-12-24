import test from 'node:test';
import assert from 'node:assert/strict';
import { expandS760SampleZip } from '../web/s760-zip-bank.js';

function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
  }
  return (crc ^ 0xffffffff) >>> 0;
}
function makeStoredZip(name, payload, corruptCrc = false) {
  const enc = new TextEncoder();
  const filename = enc.encode(name);
  const data = payload instanceof Uint8Array ? payload : new Uint8Array(payload);
  const crc = (crc32(data) + (corruptCrc ? 1 : 0)) >>> 0;
  const local = new Uint8Array(30 + filename.length + data.length);
  const lv = new DataView(local.buffer);
  lv.setUint32(0, 0x04034b50, true); lv.setUint16(4, 20, true);
  lv.setUint32(14, crc, true); lv.setUint32(18, data.length, true);
  lv.setUint32(22, data.length, true); lv.setUint16(26, filename.length, true);
  local.set(filename, 30); local.set(data, 30 + filename.length);
  const central = new Uint8Array(46 + filename.length);
  const cv = new DataView(central.buffer);
  cv.setUint32(0, 0x02014b50, true); cv.setUint16(4, 20, true);
  cv.setUint16(6, 20, true); cv.setUint32(16, crc, true);
  cv.setUint32(20, data.length, true); cv.setUint32(24, data.length, true);
  cv.setUint16(28, filename.length, true); central.set(filename, 46);
  const end = new Uint8Array(22); const ev = new DataView(end.buffer);
  ev.setUint32(0, 0x06054b50, true); ev.setUint16(8, 1, true);
  ev.setUint16(10, 1, true); ev.setUint32(12, central.length, true);
  ev.setUint32(16, local.length, true);
  return new Blob([local, central, end], { type: 'application/zip' });
}

test('extracts WAV entries from a ZIP and validates CRC and size', async () => {
  const payload = new Uint8Array([82,73,70,70,4,0,0,0,87,65,86,69]);
  const files = await expandS760SampleZip(makeStoredZip('samples/001_Test.wav', payload));
  assert.equal(files.length, 1);
  assert.equal(files[0].name, '001_Test.wav');
  assert.deepEqual(new Uint8Array(await files[0].arrayBuffer()), payload);
});

test('rejects a ZIP entry with an invalid CRC', async () => {
  const payload = new Uint8Array([1,2,3,4]);
  await assert.rejects(() => expandS760SampleZip(makeStoredZip('001_Test.wav', payload, true)), /CRC\/SIZE VALIDATION FAILED/);
});

test('rejects archives with no WAV entries', async () => {
  await assert.rejects(() => expandS760SampleZip(makeStoredZip('readme.txt', new Uint8Array([1]))), /NO WAV SAMPLES/);
});
