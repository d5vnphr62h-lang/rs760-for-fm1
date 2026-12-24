const EOCD = 0x06054b50;
const CENTRAL = 0x02014b50;
const LOCAL = 0x04034b50;

function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function findEndRecord(view) {
  const min = Math.max(0, view.byteLength - 22 - 0xffff);
  for (let offset = view.byteLength - 22; offset >= min; offset--) {
    if (view.getUint32(offset, true) === EOCD) return offset;
  }
  throw new Error('ZIP END-OF-CENTRAL-DIRECTORY RECORD NOT FOUND');
}

async function inflateRaw(bytes) {
  if (typeof DecompressionStream !== 'function') {
    throw new Error('THIS BROWSER CANNOT DECOMPRESS ZIP DEFLATE STREAMS');
  }
  const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
  return new Uint8Array(await new Response(stream).arrayBuffer());
}

export async function expandS760SampleZip(file) {
  if (!(file instanceof Blob)) throw new TypeError('A ZIP File or Blob is required');
  const bytes = await file.arrayBuffer();
  const view = new DataView(bytes);
  const end = findEndRecord(view);
  const disk = view.getUint16(end + 4, true);
  const centralDisk = view.getUint16(end + 6, true);
  const entriesOnDisk = view.getUint16(end + 8, true);
  const entries = view.getUint16(end + 10, true);
  const centralSize = view.getUint32(end + 12, true);
  const centralOffset = view.getUint32(end + 16, true);
  if (disk || centralDisk || entriesOnDisk !== entries || entries === 0xffff ||
      centralOffset + centralSize > view.byteLength) {
    throw new Error('MULTI-DISK OR ZIP64 ARCHIVES ARE NOT SUPPORTED');
  }

  const decoder = new TextDecoder('utf-8', { fatal: true });
  const extracted = [];
  let cursor = centralOffset;
  for (let index = 0; index < entries; index++) {
    if (cursor + 46 > view.byteLength || view.getUint32(cursor, true) !== CENTRAL) {
      throw new Error(`INVALID ZIP CENTRAL DIRECTORY ENTRY ${index}`);
    }
    const flags = view.getUint16(cursor + 8, true);
    const method = view.getUint16(cursor + 10, true);
    const expectedCrc = view.getUint32(cursor + 16, true);
    const compressedSize = view.getUint32(cursor + 20, true);
    const uncompressedSize = view.getUint32(cursor + 24, true);
    const nameLength = view.getUint16(cursor + 28, true);
    const extraLength = view.getUint16(cursor + 30, true);
    const commentLength = view.getUint16(cursor + 32, true);
    const localOffset = view.getUint32(cursor + 42, true);
    const endEntry = cursor + 46 + nameLength + extraLength + commentLength;
    if (endEntry > view.byteLength) throw new Error('TRUNCATED ZIP DIRECTORY ENTRY');
    const nameBytes = new Uint8Array(bytes, cursor + 46, nameLength);
    const filename = decoder.decode(nameBytes);
    cursor = endEntry;

    if (filename.endsWith('/') || !/\.wav$/i.test(filename)) continue;
    if (flags & 1) throw new Error(`ENCRYPTED ZIP ENTRY NOT SUPPORTED: ${filename}`);
    if (compressedSize === 0xffffffff || uncompressedSize === 0xffffffff || localOffset === 0xffffffff) {
      throw new Error('ZIP64 SAMPLE ENTRY NOT SUPPORTED');
    }
    if (localOffset + 30 > view.byteLength || view.getUint32(localOffset, true) !== LOCAL) {
      throw new Error(`INVALID LOCAL ZIP HEADER: ${filename}`);
    }
    const localNameLength = view.getUint16(localOffset + 26, true);
    const localExtraLength = view.getUint16(localOffset + 28, true);
    const dataStart = localOffset + 30 + localNameLength + localExtraLength;
    const dataEnd = dataStart + compressedSize;
    if (dataEnd > view.byteLength) throw new Error(`TRUNCATED ZIP SAMPLE: ${filename}`);
    const compressed = new Uint8Array(bytes, dataStart, compressedSize);
    let pcm;
    if (method === 0) pcm = compressed.slice();
    else if (method === 8) pcm = await inflateRaw(compressed);
    else throw new Error(`UNSUPPORTED ZIP COMPRESSION METHOD ${method}: ${filename}`);
    if (pcm.byteLength !== uncompressedSize || crc32(pcm) !== expectedCrc) {
      throw new Error(`ZIP CRC/SIZE VALIDATION FAILED: ${filename}`);
    }
    const basename = filename.split('/').pop();
    extracted.push(new File([pcm], basename, { type: 'audio/wav', lastModified: file.lastModified || Date.now() }));
  }
  if (!extracted.length) throw new Error('ZIP ARCHIVE CONTAINS NO WAV SAMPLES');
  return extracted;
}
