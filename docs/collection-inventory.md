# Collection inventory

## Initial supplied disk

| Field | Verified value |
|---|---|
| Filename | `waves760.sdk` |
| Size | 737,280 bytes (720 KiB) |
| SHA-256 | `fa2824eceb51b62bd30b44d0a784940d31bc56b4fc6c29148503000622ba4da1` |
| Embedded header | `S770 MR25A` |
| Embedded description | `S-760 Sound Disk` |
| Embedded version | `Ver. 2.23` |
| Copyright string | `Copyright Roland` |

The file size matches a 720 KiB floppy-disk image. The header and strings were inspected directly from the supplied bytes. This establishes that the file is a Roland S-760 sound-disk image candidate; it does not, by itself, prove every filesystem structure or audio payload has been decoded correctly.

## Accompanying documentation

### `waves760.txt`

Kenji Rikitake, dated 1 October 1996, describes this archive as an S-760 version of `waves.sdk`, originally recorded and edited by Bill Fox and obtained from the SGroup archive. It states:

- an S-550 Patch corresponds to an S-760 Partial;
- an S-550 Tone corresponds to an S-760 Sample;
- additional S-760 Patches and Performance settings were added to save the waveforms into an S-760 Volume;
- the disk format requires S-760 sound-disk format Version 2 or later;
- the archive does not contain the S-760 operating system.

These are statements from the supplied historical documentation, not yet a complete independent decode of the image.

### `waves.txt`

The companion map describes a BASIC WAVEFORMS disk. It attributes tones T11–T18 to Yamaha TX81Z waveforms and T21–T23 to Roland Juno-106 waveforms. It describes T24, named `BasWaves`, as containing the basic waveforms, with T25–T37 as subtones sharing its data. It identifies an S-550 patch/tone map, which `waves760.txt` says was adapted to S-760 terminology.

The raw image contains matching printable labels including `TXW:TX81Z waves`, `TXW:See Saw`, `TXW:TX81Z-W2` through `TX81Z-W8`, `TXW:square`, `TXW:saw`, `TXW:pulse`, `TXW:BasWaves`, `TXW:Pulse`, `TXW:Square`, and `TXW:Sine`. These strings confirm that the labels are present; they do not prove sample boundaries, sample rate, loop points, or exact object relationships.

### `bsdi720k.txt`

This note gives historical BSD/OS 2.0.1 commands for formatting, reading, and writing a 720 KiB floppy using a specific BSD device path. These commands are historical documentation only and are not an appropriate workflow for the iPhone/cloud-only intake process.

## Inspection limits

- No audio sample has yet been extracted or auditioned.
- No sample rate, bit depth, loop points, root-key metadata, or stereo pairing has been verified.
- No full Volume → Performance → Patch → Partial → Sample tree has been reconstructed.
- The image has not been modified.
