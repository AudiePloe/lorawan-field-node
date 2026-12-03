// Run with: node test-decoder.js
// Checks the decoder against known payloads, including one packed the same way
// the firmware packs it.
const assert = require("assert");
const { Decoder } = require("./datacake-decoder.js");

function hex(s) { return Buffer.from(s.replace(/\s+/g, ""), "hex"); }
function asMap(out) { return Object.fromEntries(out.map(o => [o.field, o.value])); }

// Pack like buildPayload() in the firmware.
function pack(mv, flags, sats, lat, lon) {
  const b = [mv >> 8 & 255, mv & 255, (Math.min(sats, 15) << 4) | (flags & 15)];
  for (const v of [Math.round(lat * 1e6) >>> 0, Math.round(lon * 1e6) >>> 0])
    b.push(v >>> 24 & 255, v >>> 16 & 255, v >>> 8 & 255, v & 255);
  return Buffer.from(b);
}

// 1. Documented test vector: 12.6 V, float on, fresh fix, 7 satellites.
let m = asMap(Decoder(hex("31 38 75 01 C0 F9 FA FA 21 1B 44"), 1));
assert.deepStrictEqual(m, {
  BATTERY_12V: 12.6, FLOAT_24V_PRESENT: 1, LOW_BATTERY: 0, GPS_FRESH: 1,
  SATELLITES: 7, LOCATION: "(29.424122,-98.493628)",
});

// 2. Real bench uplink (nothing wired, no fix yet): base64 from the console.
m = asMap(Decoder(Buffer.from("AxMKAAAAAAAAAAA=", "base64"), 1));
assert.deepStrictEqual(m, {
  BATTERY_12V: 0.787, FLOAT_24V_PRESENT: 0, LOW_BATTERY: 1, GPS_FRESH: 0, SATELLITES: 0,
});

// 3. Firmware-style packing round trip, southern and eastern hemisphere too.
assert.deepStrictEqual(pack(12600, 5, 7, 29.424122, -98.493628), hex("31387501C0F9FAFA211B44"));
m = asMap(Decoder(pack(13250, 4, 22, -33.856784, 151.215297), 1));
assert.strictEqual(m.SATELLITES, 15);                       // capped at 15
assert.strictEqual(m.LOCATION, "(-33.856784,151.215297)");

// 4. Too short: no output.
assert.deepStrictEqual(Decoder(hex("0313"), 1), []);

console.log("All decoder tests passed.");
