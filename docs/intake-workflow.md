# Intake workflow

## User environment

The intake process must work without requiring the user to own a Windows or macOS computer. The supported handoff path is iPhone plus iCloud Drive or Google Drive, with files uploaded into the project conversation when needed.

## Required sequence

1. Preserve the original image exactly as received.
2. Record filename, byte size, SHA-256, source, date received, and rights/provenance notes.
3. Identify the disk family and version from its header.
4. Parse the disk directory and object tables without changing the source image.
5. Produce a machine-readable inventory of Volumes, Performances, Patches, Partials, and Samples.
6. Extract audio payloads only after the filesystem layout and allocation references are understood.
7. Validate extracted audio properties and compare against known labels or reference documentation.
8. Keep extracted binaries in private cloud storage unless redistribution rights are clear. Put code, schemas, tests, and non-infringing metadata in this public repository.

## Current status

The supplied `waves760.sdk` was read directly and hashed. The raw header and embedded labels were inspected. The archive has not yet been parsed into a filesystem tree and no sample payloads have been extracted.

The historical `bsdi720k.txt` commands depend on BSD/OS and a floppy device; they are not required for this workflow and should not be given to the user as an action they must perform.

## Evidence labels

Use these labels in future reports:

- **Verified from bytes** — directly measured or read from the supplied image.
- **Documented by source** — stated in an accompanying archive note or external source.
- **Inferred** — a plausible interpretation not yet validated by the parser or hardware.
- **Not tested** — requires extraction, playback, or physical-device validation.
