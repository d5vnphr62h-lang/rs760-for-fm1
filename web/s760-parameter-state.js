// Browser-side S-760 parameter state overlay.
// This is editable object/UI state only; it does not claim to implement DSP.
export const PART_PARAMETER_SPECS = Object.freeze({
  level: Object.freeze({ min: 0, max: 127, initial: 100 }),
  pan: Object.freeze({ min: -64, max: 63, initial: 0 }),
  midiChannel: Object.freeze({ min: 0, max: 15, initial: 0 }),
  patchId: Object.freeze({ min: 0, max: 127, initial: 0 }),
});

export const PARTIAL_PARAMETER_SPECS = Object.freeze({
  tvfCutoff: Object.freeze({ min: 0, max: 127, initial: 100 }),
  tvfResonance: Object.freeze({ min: 0, max: 127, initial: 0 }),
  tvaLevel: Object.freeze({ min: 0, max: 127, initial: 100 }),
  lfoRate: Object.freeze({ min: 0, max: 127, initial: 20 }),
});

const isIndex = value => Number.isInteger(value) && value >= 0;
const clamp = (value, spec) => Math.max(spec.min, Math.min(spec.max, value));

export function createS760ParameterState() {
  const parts = new Map();
  const partials = new Map();

  function get(map, specs, index, kind) {
    if (!isIndex(index)) throw new RangeError(`Invalid ${kind} index.`);
    if (!map.has(index)) map.set(index, Object.fromEntries(
      Object.entries(specs).map(([key, spec]) => [key, spec.initial]),
    ));
    return { ...map.get(index) };
  }

  function adjust(map, specs, index, parameter, delta, kind) {
    if (!isIndex(index)) throw new RangeError(`Invalid ${kind} index.`);
    if (!Object.hasOwn(specs, parameter)) throw new RangeError(`Unknown ${kind} parameter: ${parameter}`);
    if (!Number.isInteger(delta)) throw new TypeError('Parameter delta must be an integer.');
    const current = get(map, specs, index, kind);
    const next = clamp(current[parameter] + delta, specs[parameter]);
    if (next === current[parameter]) return { changed: false, value: next };
    map.set(index, { ...current, [parameter]: next });
    return { changed: true, value: next };
  }

  return Object.freeze({
    getPart: index => get(parts, PART_PARAMETER_SPECS, index, 'Part'),
    adjustPart: (index, parameter, delta) => adjust(parts, PART_PARAMETER_SPECS, index, parameter, delta, 'Part'),
    getPartial: index => get(partials, PARTIAL_PARAMETER_SPECS, index, 'Partial'),
    adjustPartial: (index, parameter, delta) => adjust(partials, PARTIAL_PARAMETER_SPECS, index, parameter, delta, 'Partial'),
  });
}
