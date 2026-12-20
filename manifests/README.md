# Manifest format direction

No sample manifest is asserted as decoded yet. The initial manifest schema should preserve both the hierarchy and source provenance.

Minimum fields:

- disk: source filename, byte size, SHA-256, disk family, format version;
- volume: original name and source object identifier;
- performance: original name and identifier;
- patch: original name, identifier, and performance linkage;
- partial: original name, identifier, patch linkage, key/velocity zone and synthesis parameters;
- sample: original name, identifier, partial linkage, payload offset/length, encoding, sample rate, channels, root key, tuning, loop metadata, extracted-file checksum;
- provenance: source archive, author/contributor if stated, retrieval source, rights status, parser version, validation status.

Unknown values must remain null/unknown rather than being guessed. Preserve original names and identifiers alongside any normalized names.
