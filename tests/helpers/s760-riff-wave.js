/**
 * Bounded RIFF/WAVE parser for S-760 sample validation.
 * Walks chunk headers and odd-byte padding; never assumes a fixed data offset.
 */
export class RiffWaveError extends Error {
  constructor(message) { super(message); this.name = 'RiffWaveError'; }
}

const FOURCC = (bytes, offset) => String.fromCharCode(...bytes.subarray(offset, offset + 4));

export function parseRiffWave(input) {
  const bytes = input instanceof Uint8Array ? input : new Uint8Array(input);
  if (bytes.byteLength < 12) throw new RiffWaveError('WAV shorter than RIFF header');
  if (FOURCC(bytes, 0) !== 'RIFF' || FOURCC(bytes, 8) !== 'WAVE') {
    throw new RiffWaveError('missing RIFF/WAVE signature');
  }
  const view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const riffEnd = view.getUint32(4, true) + 8;
  if (riffEnd !== bytes.byteLength) throw new RiffWaveError('RIFF size does not match file length');
  const chunks = [];
  let offset = 12;
  while (offset < riffEnd) {
    if (offset + 8 > riffEnd) throw new RiffWaveError('truncated chunk header');
    const id = FOURCC(bytes, offset);
    const size = view.getUint32(offset + 4, true);
    const dataStart = offset + 8;
    const dataEnd = dataStart + size;
    if (dataEnd > riffEnd) throw new RiffWaveError(`chunk ${id} exceeds RIFF boundary`);
    chunks.push({ id, offset, dataOffset: dataStart, size });
    offset = dataEnd + (size & 1);
    if (offset > riffEnd) throw new RiffWaveError(`missing pad byte after odd-sized ${id} chunk`);
  }
  if (offset !== riffEnd) throw new RiffWaveError('chunk walk did not end at RIFF boundary');
  const all = id => chunks.filter(chunk => chunk.id === id);
  const fmtChunks = all('fmt ');
  const dataChunks = all('data');
  if (fmtChunks.length !== 1) throw new RiffWaveError('WAV must contain exactly one fmt chunk');
  if (dataChunks.length !== 1) throw new RiffWaveError('WAV must contain exactly one data chunk');
  const fmt = fmtChunks[0];
  if (fmt.size < 16) throw new RiffWaveError('fmt chunk shorter than PCM base format');
  const format = view.getUint16(fmt.dataOffset, true);
  const channels = view.getUint16(fmt.dataOffset + 2, true);
  const sampleRate = view.getUint32(fmt.dataOffset + 4, true);
  const byteRate = view.getUint32(fmt.dataOffset + 8, true);
  const blockAlign = view.getUint16(fmt.dataOffset + 12, true);
  const bitsPerSample = view.getUint16(fmt.dataOffset + 14, true);
  const data = dataChunks[0];
  if (!channels || !sampleRate || !blockAlign) throw new RiffWaveError('invalid zero-valued PCM format field');
  if (data.size % blockAlign) throw new RiffWaveError('data chunk is not aligned to complete frames');
  const frames = data.size / blockAlign;
  const smplChunks = all('smpl');
  const sampler = [];
  for (const chunk of smplChunks) {
    if (chunk.size < 36) throw new RiffWaveError('smpl chunk shorter than 36-byte sampler header');
    const base = chunk.dataOffset;
    const loopCount = view.getUint32(base + 28, true);
    const samplerDataBytes = view.getUint32(base + 32, true);
    const expectedSize = 36 + loopCount * 24 + samplerDataBytes;
    const badLoops = [];
    for (let n = 0; n < loopCount && 36 + (n + 1) * 24 <= chunk.size; n++) {
      const at = base + 36 + n * 24;
      const start = view.getUint32(at + 8, true), end = view.getUint32(at + 12, true);
      if (start > end || end >= frames) badLoops.push({ start, end });
    }
    sampler.push({ badLoops, loopCount, samplerDataBytes, declaredSize: chunk.size,
      expectedSize, loopRecordsFit: expectedSize <= chunk.size,
      loopCountMatchesChunk: expectedSize === chunk.size });
  }
  return {
    byteLength: bytes.byteLength, riffSize: riffEnd - 8,
    format, channels, sampleRate, byteRate, blockAlign, bitsPerSample,
    frames, pcmBytes: data.size, dataOffset: data.dataOffset,
    chunks, sampler,
    warnings: sampler.flatMap((s, i) => [
      ...(s.loopCountMatchesChunk ? [] :
        [`smpl[${i}] declares ${s.loopCount} loops and ${s.samplerDataBytes} sampler bytes, but chunk size is ${s.declaredSize} (expected ${s.expectedSize})`]),
      ...s.badLoops.map(l => `smpl[${i}] loop ${l.start}..${l.end} is outside the ${frames} frames`),
    ]),
  };
}
