# S-760 media and instrument model

## Target object hierarchy

The project must preserve the sampler's instrument structure rather than reducing every disk to a flat folder of WAV files.

Target conceptual hierarchy:

`Disk image → Volume → Performance → Patch → Partial → Sample`

The supplied historical note specifically describes an S-550-to-S-760 correspondence:

- S-550 Patch → S-760 Partial
- S-550 Tone → S-760 Sample

It also says S-760 Patch and Performance settings were added to place the waveforms in an S-760 Volume. This correspondence is a source-documented mapping for this archive and should not be generalized to every S-7xx disk without validation.

## Separate decoding layers

1. **Container identification** — raw image size, header, disk family, version.
2. **Filesystem decoding** — directory entries, allocation structures, object records.
3. **Instrument metadata decoding** — Volume, Performance, Patch, Partial, Sample relationships and parameter records.
4. **Audio payload extraction** — sample bytes and any encoding/compression details.
5. **Playback interpretation** — sample rate, root key, tuning, loop, envelope, velocity and key zones, stereo relationships.
6. **FM-1 adaptation** — map decoded instrument semantics to the FM-1 engine without silently discarding structure.

A successful audio extraction is not equivalent to a faithful instrument conversion. The latter requires correct interpretation of the instrument metadata and playback parameters.

## Required validation

- directory and allocation consistency;
- object-reference integrity across each hierarchy level;
- sample byte ranges within image bounds;
- sample rate and encoding identification;
- mono/stereo and channel pairing;
- root key, tuning, key range, velocity range;
- loop start/end and loop mode;
- envelope and filter parameters where present;
- repeatable extraction and checksum stability.
