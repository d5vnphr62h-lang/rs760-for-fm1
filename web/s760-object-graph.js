export const GRAPH_DATA_URL = new URL('./data/s760-cdrom-graph.json.gz.b64', import.meta.url);

export async function loadS760ObjectGraph(url = GRAPH_DATA_URL, { timeoutMs = 15000 } = {}) {
  if (!Number.isFinite(timeoutMs) || timeoutMs <= 0) throw new RangeError('Graph load timeout must be a positive number of milliseconds.');
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort(), timeoutMs);
  try {
    const response = await fetch(url, { cache: 'no-store', signal: controller.signal });
    if (!response.ok) throw new Error(`CD-ROM graph request failed: HTTP ${response.status}`);
    const encoded = (await response.text()).trim();
    if (!encoded) throw new Error('CD-ROM graph data is empty.');
  if (typeof DecompressionStream !== 'function') {
    throw new Error('This browser does not support gzip decompression required by the metadata graph.');
  }
  if (!/^[A-Za-z0-9+/]+={0,2}$/.test(encoded) || encoded.length % 4 !== 0) {
    throw new Error('CD-ROM graph is not valid Base64 data.');
  }
  const binary = atob(encoded);
  const bytes = Uint8Array.from(binary, char => char.charCodeAt(0));
  if (bytes.length < 18 || bytes[0] !== 0x1f || bytes[1] !== 0x8b) {
    throw new Error('CD-ROM graph payload is not a valid gzip stream.');
  }
  try {
    const stream = new Blob([bytes]).stream().pipeThrough(new DecompressionStream('gzip'));
    const raw = await new Response(stream).arrayBuffer();
    const jsonText = new TextDecoder('utf-8', { fatal: true }).decode(raw);
    const graph = JSON.parse(jsonText);
    validateS760ObjectGraph(graph);
    return graph;
  } catch (error) {
    if (controller.signal.aborted) {
      throw new Error(`CD-ROM graph request timed out after ${timeoutMs} ms.`);
    }
    if (error.message.startsWith('CD-ROM graph request failed:') ||
        error.message === 'CD-ROM graph data is empty.' ||
        error.message.startsWith('This browser does not support') ||
        error.message.startsWith('CD-ROM graph request timed out')) {
      throw error;
    }
    throw new Error(`CD-ROM graph gzip/UTF-8/JSON decode failed: ${error.message}`);
  } finally {
    clearTimeout(timeout);
  }
}

export function validateS760ObjectGraph(graph) {
  const kinds = ['volumes', 'performances', 'patches', 'partials', 'samples'];
  if (!graph || graph.schema_version !== 1) throw new TypeError('Unsupported or incomplete S-760 object graph.');
  for (const kind of kinds) if (!Array.isArray(graph[kind])) throw new TypeError(`S-760 graph ${kind} must be an array.`);
  if (!graph.counts || typeof graph.counts !== 'object') throw new TypeError('S-760 graph counts are missing.');
  for (const kind of kinds) if (graph.counts[kind] !== graph[kind].length) throw new Error(`S-760 graph count mismatch: ${kind}`);

  for (const [i, volume] of graph.volumes.entries()) {
    if (!volume || !Array.isArray(volume.performances)) throw new TypeError(`Volume ${i} has no Performance reference array.`);
    for (const index of volume.performances) if (!Number.isInteger(index) || index < 0 || index >= graph.performances.length) throw new RangeError(`Volume ${i} references missing Performance ${index}`);
  }
  for (const [i, performance] of graph.performances.entries()) {
    if (!performance || !Array.isArray(performance.parts)) throw new TypeError(`Performance ${i} has no Part array.`);
    for (const entry of performance.parts) {
      if (!Array.isArray(entry) || entry.length !== 2) throw new TypeError(`Performance ${i} has a malformed Part/Patch entry.`);
      const [part, patchIndex] = entry;
      if (!Number.isInteger(part) || part < 1 || part > 32 || !Number.isInteger(patchIndex) || patchIndex < 0 || patchIndex >= graph.patches.length) throw new RangeError(`Performance ${i} has an invalid Part/Patch reference`);
    }
  }
  for (const [i, patch] of graph.patches.entries()) {
    if (!patch || !Array.isArray(patch.key_zones)) throw new TypeError(`Patch ${i} has no key-zone array.`);
    for (const zone of patch.key_zones) {
      if (!Array.isArray(zone) || zone.length !== 3) throw new TypeError(`Patch ${i} has a malformed key-zone entry.`);
      const [start, end, partialIndex] = zone;
      if (!Number.isInteger(start) || !Number.isInteger(end) || start < 0 || end > 127 || start > end || !Number.isInteger(partialIndex) || partialIndex < 0 || partialIndex >= graph.partials.length) throw new RangeError(`Patch ${i} has an invalid key-zone reference.`);
    }
  }
  for (const [i, partial] of graph.partials.entries()) {
    if (!partial || !Array.isArray(partial.sample_slots) || partial.sample_slots.length !== 4) throw new TypeError(`Partial ${i} must contain exactly four SMT sample slots.`);
    for (const [slot, sampleIndex] of partial.sample_slots.entries()) {
      // null is the explicit, valid representation of an unused SMT slot.
      if (sampleIndex !== null && (!Number.isInteger(sampleIndex) || sampleIndex < 0 || sampleIndex >= graph.samples.length)) throw new RangeError(`Partial ${i} slot ${slot} references missing Sample ${sampleIndex}`);
    }
  }
  for (const [i, sample] of graph.samples.entries()) if (!sample || typeof sample.name !== 'string' || !sample.name.length) throw new TypeError(`Sample ${i} has no valid name.`);
  return true;
}

export function sampleWavFilename(sample, index) {
  const safeName = String(sample?.name || '').replace(/[^A-Za-z0-9._-]+/g, '_').replace(/_+/g, '_').replace(/^_+|_+$/g, '');
  return `${String(index + 1).padStart(3, '0')}_${safeName}.wav`;
}

export function getPartsForPerformance(graph, performanceIndex) {
  return (graph?.performances?.[performanceIndex]?.parts || []).map(([part, patchIndex]) => ({
    part, patchIndex, patch: graph.patches[patchIndex],
  }));
}

export function resolveSampleForNote(graph, selection, note) {
  const volume = graph?.volumes?.[selection?.volumeIndex];
  if (!volume || !Number.isInteger(note) || note < 0 || note > 127) return null;
  if (!volume.performances.includes(selection.performanceIndex)) return null;
  const performance = graph.performances[selection.performanceIndex];
  const partEntry = (performance.parts || []).find(([part]) => part === selection.part);
  if (!partEntry) return null;
  const patchIndex = partEntry[1];
  const patch = graph.patches[patchIndex];
  const zone = (patch.key_zones || []).find(([start, end]) => note >= start && note <= end);
  if (!zone) return { patchIndex, patch, partialIndex: null, partial: null, sampleIndex: null, sample: null };
  const partialIndex = zone[2];
  const partial = graph.partials[partialIndex];
  const sampleIndex = (partial.sample_slots || []).find(index => index !== null);
  if (sampleIndex === undefined) {
    return { patchIndex, patch, partialIndex, partial, sampleIndex: null, sample: null };
  }
  return { patchIndex, patch, partialIndex, partial, sampleIndex, sample: graph.samples[sampleIndex] };
}
