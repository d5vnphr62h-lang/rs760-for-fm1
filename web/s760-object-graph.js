export const GRAPH_DATA_URL = new URL('./data/s760-cdrom-graph.json.gz.b64', import.meta.url);

export async function loadS760ObjectGraph(url = GRAPH_DATA_URL) {
  const response = await fetch(url, { cache: 'no-store' });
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
    throw new Error(`CD-ROM graph gzip/UTF-8/JSON decode failed: ${error.message}`);
  }
  validateS760ObjectGraph(graph);
  return graph;
}

export function validateS760ObjectGraph(graph) {
  if (!graph || graph.schema_version !== 1 || !Array.isArray(graph.volumes) ||
      !Array.isArray(graph.performances) || !Array.isArray(graph.patches) ||
      !Array.isArray(graph.partials) || !Array.isArray(graph.samples)) {
    throw new TypeError('Unsupported or incomplete S-760 object graph.');
  }
  const counts = graph.counts || {};
  for (const kind of ['volumes', 'performances', 'patches', 'partials', 'samples']) {
    if (counts[kind] !== graph[kind].length) throw new Error(`S-760 graph count mismatch: ${kind}`);
  }
  for (const [volumeIndex, volume] of graph.volumes.entries()) {
    for (const index of volume.performances || []) {
      if (!Number.isInteger(index) || !graph.performances[index]) {
        throw new RangeError(`Volume ${volumeIndex} references missing Performance ${index}`);
      }
    }
  }
  for (const [performanceIndex, performance] of graph.performances.entries()) {
    for (const [part, patchIndex] of performance.parts || []) {
      if (!Number.isInteger(part) || part < 1 || part > 32 || !graph.patches[patchIndex]) {
        throw new RangeError(`Performance ${performanceIndex} has an invalid Part/Patch reference`);
      }
    }
  }
  for (const [patchIndex, patch] of graph.patches.entries()) {
    for (const [start, end, partialIndex] of patch.key_zones || []) {
      if (!Number.isInteger(start) || !Number.isInteger(end) || start < 0 || end > 127 ||
          start > end || !graph.partials[partialIndex]) {
        throw new RangeError(`Patch ${patchIndex} has an invalid key-zone reference`);
      }
    }
  }
  for (const [partialIndex, partial] of graph.partials.entries()) {
    for (const sampleIndex of partial.sample_slots || []) {
      if (sampleIndex !== null && !graph.samples[sampleIndex]) {
        throw new RangeError(`Partial ${partialIndex} references missing Sample ${sampleIndex}`);
      }
    }
  }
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
