// Datacake payload decoder for the LoRaWAN field node (11-byte payload, fPort 1).
// Paste everything into the Datacake device's payload decoder box.
// Byte layout: see docs/payload-format.md.
function Decoder(bytes, port) {
  var b = bytes;
  if (b.length < 11) return [];
  var flags = b[2] & 0x0F;   // low 4 bits
  var sats = b[2] >> 4;      // high 4 bits
  var lat = ((b[3] << 24) | (b[4] << 16) | (b[5] << 8) | b[6]) / 1000000;
  var lon = ((b[7] << 24) | (b[8] << 16) | (b[9] << 8) | b[10]) / 1000000;
  var out = [];
  out.push({ field: "BATTERY_12V", value: ((b[0] << 8) | b[1]) / 1000 });
  out.push({ field: "FLOAT_24V_PRESENT", value: (flags & 1) ? 1 : 0 });
  out.push({ field: "LOW_BATTERY", value: (flags & 2) ? 1 : 0 });
  out.push({ field: "GPS_FRESH", value: (flags & 4) ? 1 : 0 });
  out.push({ field: "SATELLITES", value: sats });
  if (!(flags & 8)) out.push({ field: "LOCATION", value: "(" + lat + "," + lon + ")" });
  return out;
}

// Lets the local test (node test-decoder.js) load this file. Datacake ignores it.
if (typeof module !== "undefined") module.exports = { Decoder: Decoder };
