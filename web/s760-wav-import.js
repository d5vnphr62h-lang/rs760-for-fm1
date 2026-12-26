import { sampleWavFilename } from './s760-object-graph.js';

export function takeSelectedFiles(input) {
  const files = Array.from(input?.files ?? []);
  if (input) input.value = '';
  return files;
}

export function isSupportedWavFile(file) {
  if (!file || typeof file.name !== 'string') return false;
  const nameMatches = /\.wav$/i.test(file.name);
  const type = String(file.type || '').toLowerCase();
  return nameMatches || type === 'audio/wav' || type === 'audio/x-wav';
}

export async function importWavFiles(files, {
  engine, objectGraph, sampleBank, decodedSampleBank, onState = () => {},
  isCurrent = () => true,
} = {}) {
  const list = Array.from(files ?? []);
  if (!list.length) return { status: 'empty' };
  if (!engine || !sampleBank || !decodedSampleBank) {
    throw new TypeError('WAV importer dependencies are incomplete.');
  }

  const emit = state => {
    if (isCurrent()) onState(state);
  };
  if (!isCurrent()) return { status: 'stale' };
  emit({ status: 'reading', message: 'READING ' + list.length + ' SELECTED FILE(S)…' });
  const wavFiles = list.filter(isSupportedWavFile);
  const rejected = list.filter(file => !isSupportedWavFile(file)).map(file => file?.name || 'unnamed file');
  if (!wavFiles.length) {
    const message = 'NO SUPPORTED WAV FILES SELECTED' +
      (rejected.length ? ' · ' + rejected.join(', ') : '');
    emit({ status: 'error', message });
    return { status: isCurrent() ? 'error' : 'stale', message, rejected };
  }

  const mapped = [];
  const unmatched = [];
  for (const file of wavFiles) {
    const sampleIndex = objectGraph?.samples.findIndex((sample, index) =>
      sampleWavFilename(sample, index).toLowerCase() === file.name.toLowerCase()) ?? -1;
    if (sampleIndex >= 0) {
      sampleBank.set(sampleIndex, file);
      decodedSampleBank.delete(sampleIndex);
      mapped.push(file);
    } else {
      unmatched.push(file);
    }
  }

  // A single WAV with no CD-ROM filename match is a direct audition request.
  // A matching filename remains a bank import, even when only one file is selected.
  if (wavFiles.length === 1 && mapped.length === 0) {
    const file = wavFiles[0];
    emit({ status: 'decoding', file, message: 'DECODING WAV · ' + file.name });
    try {
      if (typeof file.arrayBuffer !== 'function') throw new TypeError('The selected file cannot be read as binary data.');
      const audioReady = engine.ensureAudio();
      const fileData = file.arrayBuffer();
      await audioReady;
      const buffer = await engine.decodeSample(await fileData);
      if (!isCurrent()) return { status: 'stale', file };
      engine.buffer = buffer;
      const info = {
        duration: buffer.duration,
        sampleRate: buffer.sampleRate,
        frames: buffer.length,
        channels: buffer.numberOfChannels,
        name: file.name,
      };
      emit({ status: 'audition-ready', file, buffer, info, message: 'SINGLE WAV READY · PRESS A MUSICAL KEY' });
      return { status: 'audition-ready', file, buffer, info };
    } catch (error) {
      const message = error instanceof Error ? error.message : String(error);
      emit({ status: 'error', file, message });
      return { status: isCurrent() ? 'error' : 'stale', file, message };
    }
  }

  if (!objectGraph) {
    const message = 'CD-ROM INDEX IS STILL LOADING · RETRY BANK IMPORT WHEN READY';
    emit({ status: 'error', message });
    return { status: 'error', message, mapped: 0, unmatched: wavFiles };
  }
  if (!mapped.length) {
    const message = 'NO WAV FILENAMES MATCH THE S-760 SAMPLE INDEX · ' + unmatched.length + ' UNMATCHED';
    emit({ status: 'error', message });
    return { status: 'error', message, mapped: 0, unmatched };
  }

  const message = mapped.length + ' WAV FILE(S) MAPPED · DECODED ON FIRST KEY PRESS' +
    (unmatched.length ? ' · ' + unmatched.length + ' UNMATCHED' : '') +
    (rejected.length ? ' · ' + rejected.length + ' NON-WAV FILE(S) IGNORED' : '');
  emit({ status: 'bank-ready', message, mapped: mapped.length, mappedTotal: sampleBank.size, unmatched, rejected });
  return { status: 'bank-ready', mapped: mapped.length, mappedTotal: sampleBank.size, unmatched, rejected };
}
