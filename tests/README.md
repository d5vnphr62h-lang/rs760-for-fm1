# Validation test plan

The first parser and extraction implementation must include tests for:

- header recognition and unsupported-version rejection;
- 720 KiB image bounds and malformed/truncated images;
- directory, allocation-table, and object-reference integrity;
- Volume → Performance → Patch → Partial → Sample hierarchy reconstruction;
- duplicate/shared sample payload references;
- sample payload bounds and checksums;
- encoding, sample rate, bit depth, and channel count;
- root key, tuning, key range, velocity zones;
- loop points and loop mode;
- stereo pairing;
- deterministic extraction and manifest generation.

The supplied `waves760.sdk` should become a regression fixture only if its redistribution terms are confirmed. Until then, keep it outside the public repository and use derived non-infringing test metadata or synthetic fixtures.
