# CD-ROM WAV bank import UX follow-up

Date: 2027-01-01  
Branch: `work/s760-cdrom-bank-import-ux-2027-01-01`  
Tracking: [#40](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/40) · [#42 SMT slot semantics](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42)  
Pull request: https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/41

## Implemented

- DISK page includes a short instruction to select the extracted numbered WAV files and preserve their filenames.
- The selected Patch reports required Sample PCM coverage against the imported bank, separately from the active playback source.
- The status explicitly distinguishes CD-ROM active, standalone audition active and no PCM source active; retained bank files are not misrepresented as the currently selected source.
- Importing a matching CD-ROM WAV bank switches playback to the CD-ROM source.
- Importing one unrelated WAV switches back to standalone audition mode.
- In CD-ROM mode, a missing Sample displays its expected filename and cannot silently fall back to a previously loaded standalone WAV.
- Standalone audition remains available as a separate source mode.

## Important behavior

The bank importer maps files by the exact convention documented in the object-graph reconstruction: one-based, zero-padded Sample ordinal plus sanitized Sample name, e.g. `001_K4_K4-BassDrum1.wav`. Users should keep extracted filenames unchanged. Import may be performed in multiple batches; already mapped bank files remain available.

The selected Patch coverage indicator counts distinct Sample identities referenced by all its key-zone Partials. It is a bank-coverage diagnostic, not a claim that every sample is currently decoded or that all SMT mixing/stereo semantics are implemented.

## Validation boundary

Surface tests were added for import instructions, Patch PCM coverage, active-source status and source-mode isolation. The PR is draft and CI has not yet reported a run. Manual iPhone validation of importing a real extracted bank and auditioning a known CD-ROM Patch remains required.

## Next fidelity work

The bank importer and source-mode isolation do not resolve the S-760's four-slot Partial SMT behavior. That is tracked separately in [issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42). The browser currently plays only the first non-empty slot; do not describe the current result as full Partial playback, stereo reconstruction or multi-slot fidelity.
