const EOCD = 0x06054b50;
const CENTRAL = 0x02014b50;
const LOCAL = 0x04034b50;
const EOCD_MIN_BYTES = 22;
const MAX_COMMENT_BYTES = 0xffff;
const MAX_SAMPLE_ENTRY_BYTES = 16 * 1024 * 1024;

function crc32(bytes) {
  let crc = 0xffffffff;
  for (const byte of bytes) {
    crc ^= byte;
    for (let bit = 0; bit < 8; bit++) {
      crc = (crc >>> 1) ^ (0xedb88320 & -(crc & 1));
    }
  }
  return (crc ^ 0xffffffff) >>> 0;
}

function findEndRecord(view) {
  const min = Math.max(0, view.byteLength - EOCD_MIN_BYTES - MAX_COMMENT_BYTES);
  for (let offset = view.byteLength - EOCD_MIN_BYTES; offset >= min; offset--) {
    if (view.getUint32(offset, true) !== EOCD) continue;
    const commentLength = view.getUint16(offset + 20, true);
    if (offset + EOCD_MIN_BYTES + commentLength === view.byteLength) return offset;
  }
  throw new Error('ZIP END-OF-CENTRAL-DIRECTORY RECORD NOT FOUND');
}

async function inflateRaw(bytes, expectedSize) {
  if (typeof DecompressionStream !== 'function') {
    throw new Error('THIS BROWSER CANNOT DECOMPRESS ZIP DEFLATE STREAMS');
  }
  if (!Number.isInteger(expectedSize) || expectedSize < 0 || expectedSize > MAX_SAMPLE_ENTRY_BYTES) {
    throw new Error('INVALID OR OVERSIZED DECOMPRESSED ZIP SAMPLE LENGTH');
  }
  const output = new Uint8Array(expectedSize);
  const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('deflate-raw'));
  const reader = stream.getReader();
  let total = 0;
  try {
    while (true) {
      const { value, done } = await reader.read();
      if (done) break;
      if (total + value.byteLength > expectedSize) {
        await reader.cancel();
        throw new Error('DEFLATE OUTPUT EXCEEDS THE DECLARED SAMPLE SIZE');
      }
      output.set(value, total);
      total += value.byteLength;
    }
  } finally {
    reader.releaseLock();
  }
  if (total !== expectedSize) {
    throw new Error('DEFLATE OUTPUT IS SHORTER THAN THE DECLARED SAMPLE SIZE');
  }
  return output;
}

function readEntryName(decoder, bytes, offset, length) {
  try {
    return decoder.decode(new Uint8Array(bytes, offset, length));
  } catch {
    throw new Error('ZIP SAMPLE FILENAME IS NOT VALID UTF-8');
  }
}

/**
 * Index ZIP central-directory metadata without expanding WAV payloads.
 * The original Blob remains the backing source; readSample() fetches exactly
 * one compressed entry and verifies its decompressed size and CRC on demand.
 */
export async function openS760SampleZip(file) {
  if (!(file instanceof Blob)) throw new TypeError('A ZIP File or Blob is required');
  if (file.size < EOCD_MIN_BYTES) throw new Error('ZIP ARCHIVE IS TOO SMALL');

  const tailStart = Math.max(0, file.size - EOCD_MIN_BYTES - MAX_COMMENT_BYTES);
  const tail = await file.slice(tailStart).arrayBuffer();
  const tailView = new DataView(tail);
  const endInTail = findEndRecord(tailView);
  const endOffset = tailStart + endInTail;
  const disk = tailView.getUint16(endInTail + 4, true);
  const centralDisk = tailView.getUint16(endInTail + 6, true);
  const entriesOnDisk = tailView.getUint16(endInTail + 8, true);
  const entries = tailView.getUint16(endInTail + 10, true);
  const centralSize = tailView.getUint32(endInTail + 12, true);
  const centralOffset = tailView.getUint32(endInTail + 16, true);

  if (disk || centralDisk || entriesOnDisk !== entries || entries === 0xffff ||
      centralOffset === 0xffffffff || centralSize === 0xffffffff ||
      centralOffset + centralSize > endOffset) {
    throw new Error('MULTI-DISK OR ZIP64 ARCHIVES ARE NOT SUPPORTED');
  }

  const centralBytes = await file.slice(centralOffset, centralOffset + centralSize).arrayBuffer();
  const centralView = new DataView(centralBytes);
  const decoder = new TextDecoder('utf-8', { fatal: true });
  const entriesByName = new Map();
  let cursor = 0;
  let wavCount = 0;

  for (let index = 0; index < entries; index++) {
    if (cursor + 46 > centralView.byteLength ||
        centralView.getUint32(cursor, true) !== CENTRAL) {
      throw new Error(`INVALID ZIP CENTRAL DIRECTORY ENTRY ${index}`);
    }

    const flags = centralView.getUint16(cursor + 8, true);
    const method = centralView.getUint16(cursor + 10, true);
    const expectedCrc = centralView.getUint32(cursor + 16, true);
    const compressedSize = centralView.getUint32(cursor + 20, true);
    const uncompressedSize = centralView.getUint32(cursor + 24, true);
    const nameLength = centralView.getUint16(cursor + 28, true);
    const extraLength = centralView.getUint16(cursor + 30, true);
    const commentLength = centralView.getUint16(cursor + 32, true);
    const localOffset = centralView.getUint32(cursor + 42, true);
    const entryEnd = cursor + 46 + nameLength + extraLength + commentLength;
    if (entryEnd > centralView.byteLength) throw new Error('TRUNCATED ZIP DIRECTORY ENTRY');

    const filename = readEntryName(decoder, centralBytes, cursor + 46, nameLength);
    cursor = entryEnd;
    if (filename.endsWith('/') || !/\.wav$/i.test(filename)) continue;
    wavCount++;

    if (flags & 1) throw new Error(`ENCRYPTED ZIP ENTRY NOT SUPPORTED: ${filename}`);
    if (flags & 0x40) throw new Error(`STRONG ENCRYPTION NOT SUPPORTED: ${filename}`);
    if (method !== 0 && method !== 8) {
      throw new Error(`UNSUPPORTED ZIP COMPRESSION METHOD ${method}: ${filename}`);
    }
    if (compressedSize === 0xffffffff || uncompressedSize === 0xffffffff ||
        localOffset === 0xffffffff) {
      throw new Error('ZIP64 SAMPLE ENTRY NOT SUPPORTED');
    }
    if (uncompressedSize > MAX_SAMPLE_ENTRY_BYTES) {
      throw new Error(`ZIP SAMPLE EXCEEDS THE ${MAX_SAMPLE_ENTRY_BYTES}-BYTE ENTRY LIMIT: ${filename}`);
    }
    if (localOffset + 30 > centralOffset) {
      throw new Error(`INVALID LOCAL ZIP HEADER BOUNDS: ${filename}`);
    }

    const basename = filename.split('/').pop();
    if (entriesByName.has(basename.toLowerCase())) {
      throw new Error(`DUPLICATE WAV BASENAME IN ZIP ARCHIVE: ${basename}`);
    }
    entriesByName.set(basename.toLowerCase(), {
      filename,
      basename,
      flags,
      method,
      expectedCrc,
      compressedSize,
      uncompressedSize,
      localOffset,
    });
  }

  if (cursor > centralView.byteLength) throw new Error('ZIP CENTRAL DIRECTORY BOUNDS INVALID');
  if (!wavCount) throw new Error('ZIP ARCHIVE CONTAINS NO WAV SAMPLES');

  async function readSample(entry) {
    const localHeader = await file.slice(entry.localOffset, entry.localOffset + 30).arrayBuffer();
    const localView = new DataView(localHeader);
    if (localView.getUint32(0, true) !== LOCAL) {
      throw new Error(`INVALID LOCAL ZIP HEADER: ${entry.filename}`);
    }
    const localFlags = localView.getUint16(6, true);
    const localMethod = localView.getUint16(8, true);
    const localNameLength = localView.getUint16(26, true);
    const localExtraLength = localView.getUint16(28, true);
    if (localFlags !== entry.flags || localMethod !== entry.method) {
      throw new Error(`LOCAL/CENTRAL ZIP HEADER MISMATCH: ${entry.filename}`);
    }
    const localNameBytes = await file.slice(
      entry.localOffset + 30, entry.localOffset + 30 + localNameLength,
    ).arrayBuffer();
    const localName = readEntryName(decoder, localNameBytes, 0, localNameLength);
    if (localName !== entry.filename) {
      throw new Error(`LOCAL/CENTRAL ZIP FILENAME MISMATCH: ${entry.filename}`);
    }
    const dataStart = entry.localOffset + 30 + localNameLength + localExtraLength;
    const dataEnd = dataStart + entry.compressedSize;
    if (dataStart > centralOffset || dataEnd > centralOffset) {
      throw new Error(`ZIP SAMPLE DATA OVERLAPS CENTRAL DIRECTORY: ${entry.filename}`);
    }
    if (dataEnd > file.size) throw new Error(`TRUNCATED ZIP SAMPLE: ${entry.filename}`);

    const compressed = new Uint8Array(await file.slice(dataStart, dataEnd).arrayBuffer());
    const payload = entry.method === 0 ? compressed : await inflateRaw(compressed, entry.uncompressedSize);
    if (payload.byteLength !== entry.uncompressedSize || crc32(payload) !== entry.expectedCrc) {
      throw new Error(`ZIP CRC/SIZE VALIDATION FAILED: ${entry.filename}`);
    }
    return payload.buffer.slice(payload.byteOffset, payload.byteOffset + payload.byteLength);
  }

  return Object.freeze({
    name: file.name || 'sample-bank.zip',
    wavCount,
    mappedNameCount: entriesByName.size,
    getFile(name) {
      const entry = entriesByName.get(String(name).toLowerCase());
      if (!entry) return null;
      return Object.freeze({
        name: entry.basename,
        size: entry.uncompressedSize,
        source: 'zip-entry',
        arrayBuffer: () => readSample(entry),
      });
    },
  });
}
