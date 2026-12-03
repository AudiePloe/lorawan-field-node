# Payload format

Every uplink is **11 bytes on fPort 1**, unconfirmed. Multi-byte values are big-endian.

| Byte | Field | Notes |
|---|---|---|
| 0-1 | Battery voltage (mV) | Unsigned. 12600 = 12.60V |
| 2 | Flags (bits 0-3) and satellites (bits 4-7) | See below |
| 3-6 | Latitude | Signed int32, degrees x 1,000,000 |
| 7-10 | Longitude | Signed int32, degrees x 1,000,000 |

## Byte 2

| Bit | Value | Meaning |
|---|---|---|
| 0 | 0x01 | 24V present at the float input (the PC817 is conducting) |
| 1 | 0x02 | Battery below the low threshold (11.8V by default) |
| 2 | 0x04 | The position in this packet is a fresh fix |
| 3 | 0x08 | No fix since power-up, so latitude and longitude are not valid |
| 4-7 | 0x10-0xF0 | Satellites in use, 0 to 15 (more than 15 reports as 15) |

If the GPS has fixed before but not this time, flag 4 is clear and the packet carries the last good position.

`FLOAT_24V_PRESENT` reports the electrical state, not the tank level. Whether 1 means full or empty depends on how the float is wired.

## Why 11 bytes

In US915, DR0 (SF10, 125 kHz) allows at most 11 bytes of application payload, because the FCC limits each transmission to 400 ms. SF10 is the longest-range data rate available for uplinks, so the layout packs the satellite count into the spare half of the flags byte to stay at 11 bytes. A 12th byte would force SF9 and give up about 2.5 dB of link budget.

One uplink costs one Helium data credit (one credit covers up to 24 bytes).

## Examples

| Hex | Decodes to |
|---|---|
| `31 38 75 01 C0 F9 FA FA 21 1B 44` | 12.6V, float 24V present, battery OK, fresh fix, 7 satellites, (29.424122, -98.493628) |
| `03 13 0A 00 00 00 00 00 00 00 00` | 0.787V (nothing on the battery input), low battery, no fix since power-up |

The second example is a real uplink from the bench, shown by the console in base64 as `AxMKAAAAAAAAAAA=`.

The decoder in [`decoder/datacake-decoder.js`](../decoder/datacake-decoder.js) returns `BATTERY_12V`, `FLOAT_24V_PRESENT`, `LOW_BATTERY`, `GPS_FRESH`, `SATELLITES` and `LOCATION` (omitted while flag 8 is set). Run `node decoder/test-decoder.js` to check it.
