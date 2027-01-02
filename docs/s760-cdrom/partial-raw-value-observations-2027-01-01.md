# CDROM2 Partial raw-value observations

Date: 2027-01-01  
Source: verified `CDROM2.iso`, SHA-256 `1e3e25be27366d9499927417cf9a8194cc66269bca263466ce576e26b8291618`  
Related: [Issue #42](https://github.com/d5vnphr62h-lang/rs760-for-fm1/issues/42), [PR #45](https://github.com/d5vnphr62h-lang/rs760-for-fm1/pull/45)

This note records raw values from the 614 non-empty component slots in the 376 Partial records. Signed fields are displayed as signed 8-bit values; all other fields are raw unsigned bytes. These are source-image observations, not proof of hardware interpretation.

## Active SMT component field distributions

| Field | Observed values (value: occurrences) |
|---|---|
| Pitch key-follow | 0:403, 2:2, 8:209 |
| Sample level | 21:4, 43:4, 50:2, 60:2, 64:4, 80:5, 85:4, 90:2, 92:2, 95:2, 100:2, 106:4, 107:1, 127:576 |
| Sample pan | -32:215, -9:1, -8:1, 0:176, 8:1, 9:1, 32:215, 34:2, 35:1, 37:1 |
| Coarse tune | -30:2, -24:4, -12:59, -3:1, 0:513, 2:1, 5:4, 7:2, 12:28 |
| Fine tune | -1:1, 0:609, 1:1, 20:3 |
| Velocity low | 1:612, 55:1, 100:1 |
| Fade low | 0:610, 20:4 |
| Velocity high | 54:1, 100:1, 127:612 |
| Fade high | 0:611, 20:3 |

## Values requiring explicit caution

- Four active component Pan fields contain raw values outside the documented ordinary pan range: Partial `CRY:Oyster Shell`, components 1 and 2, values 34 and 37; Partial `CRY:Dream Jungle`, components 3 and 4, values 34 and 35.
- The independent S7xx reader/writer notes identify 34 as Key+ and 35 as Key-. The raw value 37 is not explained by the evidence currently recorded here. Preserve it as raw value 37; do not normalize it or assume it is a typo.
- The parser stores component pan as signed 8-bit, which preserves these positive enum-like values. It must not clamp values to -32..32.
- Across all 376 Partial records, TVF filter-mode raw byte values are 255 (343 records), 0 (32 records), and 1 (1 record). The independent source notes mention -1 as Off, but the parser should continue to preserve raw unsigned 255 rather than silently converting it until the exact enum mapping is verified.
- Component distributions above include only slots whose Sample index is not `0xFFFF`; empty component payload bytes are excluded.

## Implication for implementation

Keep raw enum/parameter values losslessly in the diagnostic graph. Do not implement panning modes, filter mode labels, or SMT mixing behavior from assumptions alone. Resolve raw value 37 and confirm enum mappings against authoritative documentation, independent implementations, or captured S-760 display/hardware evidence before applying semantic conversions.
