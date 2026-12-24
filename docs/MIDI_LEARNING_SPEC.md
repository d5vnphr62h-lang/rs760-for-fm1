# MIDI Learning Specification — Roland S-760 × M-VAVE FM-1

**Status:** Draft technical contract  
**Project:** `d5vnphr62h-lang/rs760-for-fm1`  
**Target branch:** `work/s760-midi-autolearn-alpha-0.1`  
**Scope:** Browser-based S-760 virtual instrument and physical FM-1 MIDI controller  
**Governance:** No merge, firmware flash, or hardware write is authorized by this document.

## 1. Purpose

Define a deterministic, testable MIDI connection and learning model between the S-760 webplayer and the M-VAVE FM-1.

The webplayer must:
- discover available MIDI endpoints where the browser exposes Web MIDI;
- identify a likely FM-1 endpoint without assuming that a port name proves device identity;
- inventory observed MIDI messages and control-change activity;
- learn a control only through an explicit, attributable observation or a verified firmware profile;
- route musical notes to the S-760 voice engine;
- expose input/output port and MIDI channel selection;
- prevent feedback loops and stuck notes;
- recover safely from disconnects, permission changes and device resynchronization.

The FM-1 remains a controller. It does not become an S-760-specific device merely because the webplayer is open.

## 2. Non-negotiable invariants

1. **All 27 physical FM-1 keys remain musical input.** Every key retains its verified Note On/Off role. No key may be reassigned to a menu, MIDI Learn command, transport action, bank select, or parameter shortcut.
2. **No invented control semantics.** An observed CC number is not automatically named Volume, Filter, Tune, or another function.
3. **Unknown means unknown.** Unknown controls remain visible in an inventory with raw channel/CC/value observations, but do not alter S-760 parameters.
4. **No implicit writes to FM-1 firmware or persistent device memory.** Learning is performed in the webplayer profile unless a future, separately approved protocol explicitly supports device-side configuration.
5. **No automatic MIDI echo.** Input messages are not mirrored to MIDI OUT unless an explicit, narrowly scoped routing feature requires it.
6. **No stuck notes.** Disconnect, port replacement, channel change, panic, page teardown, or loss of MIDI access must release notes owned by that input source.
7. **Source ownership is preserved.** A Note Off from one source must not release a note still held by another source.
8. **Web MIDI limitations are reported honestly.** On iOS browsers using WebKit, Web MIDI may be unavailable; the UI must not imply that a USB cable alone guarantees browser MIDI access.

## 3. System boundaries

### 3.1 Webplayer responsibilities

The webplayer owns:
- Web MIDI permission and endpoint enumeration;
- endpoint selection and reconnect handling;
- raw MIDI parsing and normalization;
- channel filtering;
- CC observation and learning workflow;
- verified device-profile matching;
- mapping storage and profile versioning;
- routing to S-760 musical and parameter interfaces;
- output selection and outbound message encoding;
- event diagnostics and testable status reporting.

### 3.2 FM-1 responsibilities

The FM-1 supplies MIDI messages according to the active firmware's actual behavior. The webplayer must not assume undocumented message mappings.

The FM-1 firmware/profile contract must establish, through captured traces and documentation:
- USB MIDI identity and port naming, if exposed;
- BLE MIDI identity and port naming, if exposed;
- key Note On/Off encoding, channel and velocity behavior;
- each encoder/button's message type, CC or note number, channel, value range and relative/absolute encoding;
- whether controls emit on press, release, movement, or a combination;
- whether firmware versions change any of these behaviors.

Until verified, only the 27-key musical input is treated as a guaranteed control contract. Other controls are provisional observations.

## 4. MIDI transport and platform behavior

### 4.1 Web MIDI

Use the browser Web MIDI API when available and permitted. Feature detection must check API presence and permission/access errors; it must not rely on user-agent strings alone.

Enumerate input and output ports independently. A selected input does not imply a matching output exists. Handle:
- permission prompt and denial;
- no ports present;
- one candidate port;
- multiple candidate ports;
- port state changes;
- device unplug/replug;
- access object state changes;
- browser suspension and page visibility changes.

### 4.2 Platform fallback

If Web MIDI is unavailable, show a clear unsupported state and preserve all non-MIDI webplayer functionality. In particular, do not claim that iOS Chrome can access USB MIDI through Web MIDI: iOS Chrome uses WebKit and may not expose Web MIDI.

BLE MIDI is not a guaranteed fallback. It is available only when the browser and operating system expose a compatible MIDI transport to the page.

### 4.3 USB and BLE are separate endpoints

Treat USB MIDI and BLE MIDI as separate transports and endpoint identities. Do not merge their event streams into one logical device without an explicit user choice and source ownership separation.

## 5. Device discovery and confidence model

Discovery is evidence-based and must not equate a friendly port name with verified hardware identity.

Suggested states:
- `UNAVAILABLE`: Web MIDI API absent.
- `PERMISSION_REQUIRED`: access not yet granted.
- `PERMISSION_DENIED`: access rejected.
- `NO_PORTS`: no MIDI endpoints enumerated.
- `CANDIDATE`: port name or observed behavior suggests FM-1, not yet confirmed.
- `SELECTED_UNVERIFIED`: user selected a port, but firmware identity/mapping is not verified.
- `PROFILE_MATCHED`: exact verified profile fingerprint matched.
- `CONNECTED`: selected endpoint is active and usable.
- `DISCONNECTED`: selected endpoint disappeared.
- `ERROR`: unrecoverable endpoint/API error.

A profile match must use a stable, documented fingerprint. Candidate evidence may include manufacturer/name strings and a controlled observation sequence, but those are not proof unless validated against captured hardware traces.

If exactly one plausible FM-1-like port is present, the webplayer may preselect it as a candidate. It must still display the selected endpoint and allow manual override. If several plausible ports exist, require explicit selection.

Never silently switch a live input to a different endpoint after a disconnect.

## 6. Event normalization and routing

Normalize every incoming message into a source-tagged event before routing.

Minimum normalized fields:
- transport: USB / BLE / other supported browser MIDI transport;
- endpoint identity: stable port identifier where available, plus current display name;
- source session identifier;
- timestamp from a monotonic clock;
- status/message type;
- MIDI channel (0–15 internally; display 1–16);
- data1 and data2;
- parsed semantic type: NOTE_ON, NOTE_OFF, CC, PROGRAM_CHANGE, PITCH_BEND, CHANNEL_PRESSURE, POLY_PRESSURE, SYSTEM, or UNKNOWN;
- raw bytes for diagnostics.

Recommended pipeline:

`MIDI Input → Endpoint Gate → Parser → Normalizer → Channel Filter → Source Ownership → Central Router → S-760 Engine / Learning Inventory`

The router must be the sole authority for forwarding musical and parameter events. Learning observation must not consume or mutate the original event.

## 7. Musical key handling

The 27 FM-1 keys are musical input only.

Requirements:
- preserve the verified FM-1 note-number mapping; do not infer it from visual key positions;
- preserve Note On velocity;
- treat Note On with velocity zero as Note Off;
- pair Note On/Off by source session, channel and note;
- support overlapping notes and repeated same-pitch notes according to explicit voice ownership;
- on input disconnect or channel change, release all notes owned by that source;
- All Notes Off / panic must clear ownership safely without affecting unrelated sources unless the user requests global panic.

The currently established webplayer contract uses MIDI notes 60–86 for its 27-key virtual keyboard. This does not by itself prove the physical FM-1 sends the same range; verify physical traces before declaring parity.

## 8. MIDI channel selection

Provide independent input and output channel settings:
- Input: Omni (default) or Channel 1–16.
- Output: Off, Omni where valid for the target message, or Channel 1–16 according to the output operation.

For incoming channel messages, filter before S-760 routing and before semantic learning unless the user chooses an all-channel inventory mode. Record the original channel even when a channel filter is active.

Changing the input channel must:
1. stop accepting new events on the old selection;
2. release notes owned by the affected source;
3. update the filter atomically;
4. preserve the raw observation history;
5. show the active channel clearly.

Do not rewrite incoming channel numbers in the raw log. Any channel remapping must be a separate explicit routing feature.

## 9. CC inventory and learning

### 9.1 Passive inventory

Record observed CCs by endpoint, channel and CC number. Track:
- first/last observed time;
- event count;
- minimum and maximum value;
- most recent value;
- value sequence or bounded diagnostic sample;
- whether the CC is known, candidate, learned, verified, ignored or conflicting.

The inventory is descriptive. It does not assign a parameter automatically.

### 9.2 Explicit learn workflow

For a user-selected S-760 target parameter:
1. user activates Learn for that parameter;
2. webplayer enters a bounded listening window;
3. user moves or presses exactly one intended FM-1 control;
4. webplayer captures candidate messages with endpoint, channel, type, number and value behavior;
5. webplayer asks for confirmation if the observation is ambiguous;
6. confirmed mapping is stored as a user mapping, not as a verified firmware fact;
7. a test action demonstrates the mapping without changing unrelated parameters.

If multiple CCs change, multiple endpoints are active, or the same CC is already assigned incompatibly, mark the learn attempt ambiguous and do not commit it silently.

### 9.3 Relative versus absolute controls

Determine encoding from observed sequences and explicit confirmation:
- absolute: value represents a position;
- relative: value represents direction/increment under a known encoding;
- button: value transition represents press/release or toggle;
- unknown: insufficient evidence.

Do not infer relative encoding from a single event. Do not assume 0–127 absolute behavior for every controller.

### 9.4 Conflict policy

A CC may be observed on several channels or endpoints. Treat these as distinct source mappings. Prevent duplicate active assignments to the same target unless the user explicitly enables multi-source control.

Conflicts must be visible and deterministic. Do not use last-writer-wins as an undocumented policy.

## 10. Verified FM-1 firmware profiles

A verified profile is versioned and backed by hardware evidence.

Profile fields should include:
- profile ID and schema version;
- firmware version and verification status;
- transport and endpoint fingerprint rules;
- key Note On/Off mapping;
- control descriptors;
- message type, channel behavior and number;
- absolute/relative/button encoding;
- value range and scaling;
- press/release semantics;
- known limitations;
- trace fixture references and test provenance.

Profile matching rules:
- exact verified match: load the profile automatically;
- likely but not exact match: offer as a candidate, require confirmation;
- unknown firmware or conflicting trace: use generic MIDI mode and preserve inventory only.

Do not label a profile as V16 until the exact V16 behavior has been captured and reviewed. Do not extrapolate a V16 map to V15 or earlier firmware.

## 11. Output routing and feedback

Input and output selection are independent. Output is disabled until a valid output endpoint is selected.

Outbound messages must be generated from explicit webplayer actions or a separately specified feedback contract. Do not echo all incoming messages.

If future FM-1 LED/display feedback is implemented:
- define message ownership and direction;
- use a dedicated feedback allowlist;
- suppress messages that originated from the same feedback path;
- include rate limiting and state resynchronization;
- never let feedback alter musical note ownership.

## 12. Persistence and profile storage

Persist user-created mappings separately from verified firmware profiles.

Each mapping must record:
- schema version;
- source endpoint/profile association;
- channel policy;
- source message descriptor;
- target S-760 parameter/action;
- encoding/scaling;
- creation and last-confirmed metadata;
- enabled/disabled state.

On profile/schema migration, preserve the original mapping and report any mapping that cannot be migrated safely. Do not overwrite a verified profile with user-learned data.

## 13. Disconnect, reconnect and RESYNC

On disconnect:
- mark endpoint disconnected;
- release all notes owned by its source session;
- stop accepting its CC events;
- retain diagnostic history and mapping configuration;
- do not switch to another endpoint automatically.

On reconnect:
- enumerate ports again;
- match by stable identity and verified profile evidence;
- require user selection if identity is ambiguous;
- create a new source session;
- restore mappings only after endpoint association is confirmed;
- clear stale held-note state before accepting new events.

RESYNC must reset transient state, not persistent mappings. A reconnect must never replay stale Note On events.

## 14. UI requirements

The SYSTEM screen should expose:
- MIDI input endpoint;
- MIDI output endpoint;
- connection/permission status;
- firmware/profile status and confidence;
- input channel: Omni / 1–16;
- output channel policy;
- CC inventory count and recent activity;
- Learn state and current target;
- mapping list with verified/user-learned/unknown status;
- disconnect and error diagnostics.

Keep the interface compact for the FM-1 landscape display. The 27-key musical input remains available and is never repurposed for learning commands.

## 15. Diagnostics and privacy

Diagnostics should be local by default. Do not transmit raw MIDI traces or device identifiers to a remote service without explicit user consent.

A support export may include:
- browser/platform capability flags;
- endpoint display names and redacted identifiers;
- message counts and parsed event summaries;
- firmware profile ID and confidence;
- errors and reconnect transitions.

Avoid recording unrelated system-exclusive payloads. System messages should be ignored by the S-760 control router unless a future feature explicitly requires them.

## 16. Test and acceptance matrix

### A. Discovery and permission
- Web MIDI absent → clear unsupported state; no crash.
- Permission prompt, grant and denial → correct states.
- Zero, one and multiple endpoints → deterministic selection behavior.
- Disconnect/reconnect → no silent endpoint substitution.
- USB and BLE endpoints remain independently selectable.

### B. Parsing and normalization
- Note On, Note Off and Note On velocity zero.
- CC 0–127 values and all 16 channels.
- Program Change, Pitch Bend, Channel Pressure and unknown status handling.
- Malformed/short messages rejected safely.
- Raw bytes and normalized fields agree.

### C. Musical input and ownership
- All 27 keys produce musical events only.
- Note range and key-to-note mapping verified from hardware traces.
- Overlapping same-note events from two sources retain independent ownership.
- Disconnect releases only notes owned by the disconnected source.
- Channel change releases affected held notes.

### D. Learning
- One CC movement yields an inventory observation, not an automatic semantic mapping.
- Explicit Learn captures the intended control.
- Multiple changing CCs produce an ambiguity result.
- Relative/absolute/button classification requires adequate evidence.
- Conflicting assignments are surfaced and not silently overwritten.
- User-learned mappings remain distinct from verified firmware profiles.

### E. Routing and feedback
- Input and output ports can be selected independently.
- No default MIDI echo.
- Feedback allowlist prevents echo loops.
- Output channel encoding is verified.
- MIDI output unavailable does not block MIDI input.

### F. Platform and lifecycle
- Desktop Chrome Web MIDI.
- Android Chrome Web MIDI where supported.
- iOS Chrome/Safari unsupported state where Web MIDI is unavailable.
- Browser suspension, page teardown and permission revocation.
- Reconnect and RESYNC do not replay stale notes.

### G. Regression
- Existing 27-key virtual keyboard contract remains MIDI 60–86.
- Existing S-760 sample audition and voice allocator tests remain green.
- No change to disk parsing, sample data or unrelated S-760 project areas.

## 17. Implementation phases

**Phase 1 — Generic MIDI foundation**
- capability and permission states;
- input/output enumeration and selection;
- parser/normalizer;
- channel filter;
- source ownership and panic/disconnect release;
- diagnostics.

**Phase 2 — CC inventory and explicit Learn**
- passive CC inventory;
- bounded learn window;
- ambiguity/conflict detection;
- user mapping persistence;
- compact SYSTEM UI.

**Phase 3 — FM-1 hardware verification**
- capture USB and BLE traces;
- test exact firmware versions separately;
- verify all 27 key note numbers and velocity behavior;
- document each encoder/button mapping;
- produce fixtures and a reviewed profile.

**Phase 4 — Verified automatic profile adoption**
- profile fingerprint matching;
- automatic loading only on exact verified match;
- candidate confirmation for uncertain matches;
- regression tests and device test report.

**Phase 5 — Optional FM-1 feedback**
- only after a documented output protocol exists;
- explicit allowlist, echo prevention, rate limiting and RESYNC.

## 18. Definition of done

The MIDI Learning feature is not complete merely because a port appears or CC events are visible.

Completion requires:
- all 27 physical keys verified as musical Note On/Off input;
- endpoint selection and channel filtering tested;
- source ownership and disconnect cleanup tested;
- CC inventory and explicit Learn tested with ambiguity/conflict cases;
- verified firmware profile backed by reproducible hardware traces;
- no invented semantic mappings;
- no MIDI echo or stuck notes;
- CI green on the exact candidate commit;
- hardware validation reported separately from browser/host tests.

**Current evidence boundary:** The webplayer has a generic discovery/inventory foundation, channel selection, Note forwarding and host tests from prior implementation work. Exact semantic FM-1 control mappings remain unverified until physical traces for the specific firmware version are captured. This document does not claim that those mappings or hardware tests are complete.
