# WAV import and CD-ROM graph loading — issue #23

Branch: `fix/s760-wav-import-library-loading-2026-12-26`
Base: Alpha webplayer `db9f0b0f7dd5d44324329ddf50cca220143973ca`

## Changes
- Extracted WAV selection and bank mapping into a testable module.
- File selection now clears the hidden input value after capturing the FileList, allowing the same file to be selected again.
- Single-WAV loading reports reading/decoding progress and explicit success/failure states.
- All import errors are propagated to the visible Performance, Partial, Sample and Disk status surfaces rather than only to the Disk page.
- Multi-file imports must match the validated S-760 sample naming convention; unmatched banks no longer appear to load successfully.
- CD-ROM object-graph fetch and body reading now have a 15-second abort timeout and clear timeout errors.
- Added tests for selection/reset, valid WAV decoding, read/decode failure, bank mapping/cache invalidation, unmatched files, pending graph state, graph success, HTTP failure and request timeout.

## Validation boundary
Host tests validate application import state and graph-loader behavior using deterministic fakes. They do not prove iOS Safari or Android Chrome file-picker behavior, browser decoder support for every WAV encoding, or real CD-ROM ZIP/PCM sample loading. Manual mobile verification remains required.
