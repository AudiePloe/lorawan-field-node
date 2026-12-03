# LoRaWAN Field Node

A solar battery powered LoRaWAN sensor node for remote equipment. It reports **GPS position**, **12V battery voltage** and the state of a **24V float switch** over the public [Helium](https://www.helium.com/) network, and shows everything on a [Datacake](https://datacake.co/) dashboard with a map, gauges and alerts.

The goal was to monitor existing remote systems without running new wires or paying for a cellular plan per site: the node rides on existing community LoRaWAN coverage, and each reading costs a fraction of a cent.

| | |
|---|---|
| **Board** | LilyGO T3 V1.6.1 (TTGO LoRa32 V2.1), ESP32 + SX1276, 915 MHz |
| **Network** | LoRaWAN US915, sub-band 2, OTAA, Class A, over Helium |
| **Network server** | [MeteoScientific console](https://console.meteoscientific.com) (hosted ChirpStack) |
| **Dashboard** | Datacake, fed by an HTTP (JSON) integration |
| **Payload** | 11 bytes at SF10, the longest-range data rate US915 allows for this size |
| **Running cost** | 1 data credit ($0.0001) per uplink, about $3.50 per node per year at 15-minute reports |

## Status

| Part | State |
|---|---|
| Sensor wiring, battery divider, float input | Working on the bench |
| OTAA join and uplinks through Helium | Working (bench, SF10) |
| Datacake decoder | Working, covered by a local test suite |
| GPS on the node | Module gets a fix; data line to the board being debugged |
| Deep-sleep production firmware | Written, not yet run on hardware |
| Field install, current draw measurement | Not done yet |

The schematic is marked DRAFT until the full node has been built and measured.

## How it fits together

```mermaid
flowchart LR
    subgraph Site["Remote site"]
        BAT["12V solar battery"] --> FUSE["1A fuse + TVS"] --> BUCK["LM2596 buck, 5V"] --> NODE["T3 LoRa32 (ESP32 + SX1276)"]
        BAT -. divider .-> NODE
        GPS["NEO-6M GPS"] -- UART --> NODE
        FLOAT["24V float circuit"] -- "PC817 opto (isolated)" --> NODE
    end
    NODE -- "LoRaWAN 915 MHz" --> HS["Helium hotspots"]
    HS --> NS["MeteoScientific (ChirpStack)"]
    NS -- "HTTP JSON webhook" --> DC["Datacake: decoder, map, alerts"]
```

## Hardware highlights

- **Separate grounds, by design.** In the target system the 12V battery negative is never tied to the 24V converter negative. The node runs from the battery, and the 24V float signal crosses over through a PC817 opto-isolator, so only light crosses the barrier.
- **Protected 12V input.** A 1A fuse, then an SMBJ18A TVS diode to clamp spikes from the solar charger, then a buck converter to 5V.
- **Battery sensing.** A 100k / 22k divider with a 100 nF filter cap scales up to about 17V into the ESP32 ADC, calibrated against a multimeter.
- **GPS power gating (optional).** An IRLML6402 P-channel MOSFET switches the GPS on only while it takes a fix, to save battery on units without solar.
- **Wake on change.** The float input is on an RTC-capable pin, so a float change wakes the node from deep sleep and sends immediately.

Full drawings: [`hardware/schematic/field-node-schematic.pdf`](hardware/schematic/field-node-schematic.pdf) (5 sheets: power, battery sense, isolated float input, GPS and board connections, wire list). Pinout and circuit notes: [`hardware/wiring.md`](hardware/wiring.md). Parts: [`hardware/bom.csv`](hardware/bom.csv).

## Repository layout

```
firmware/
  bench_test/       Arduino sketch: checks battery, float and GPS on Serial and the OLED
  lorawan_test/     Arduino sketch: joins the network and sends the real payload, stays awake
  field-node/       PlatformIO project: production firmware with deep sleep
decoder/
  datacake-decoder.js   Paste into Datacake
  test-decoder.js       node test-decoder.js
hardware/
  schematic/        PDF schematic and the Python script that draws it
  wiring.md         Pin table and circuit notes
  bom.csv           Parts list with estimated prices
docs/
  payload-format.md Byte layout
  network-setup.md  MeteoScientific and Datacake setup
```

## Getting started

Work through the three firmware stages in order. Each one proves a layer before the next adds to it.

1. **Bench test** (`firmware/bench_test`). Open in Arduino IDE with the ESP32 board package, install TinyGPSPlus and Adafruit SSD1306, upload, and open the Serial Monitor at 115200. It prints the battery voltage, float state and GPS status every 2 seconds and shows them on the OLED.
2. **LoRaWAN test** (`firmware/lorawan_test`). Register the device ([`docs/network-setup.md`](docs/network-setup.md)), copy `secrets.example.h` to `secrets.h` and paste your keys, install the MCCI LoRaWAN LMIC library, and upload. It joins, then sends on startup, every 5 minutes, on a float change, and when you type `s` in the Serial Monitor.
3. **Production firmware** (`firmware/field-node`). Copy `include/credentials.example.h` to `include/credentials.h`, then `pio run -t upload`. It reads, sends, and deep-sleeps for 15 minutes or until the float changes.

Key files (`secrets.h`, `credentials.h`) are in `.gitignore`.

## Payload

| Bytes | Content |
|---|---|
| 0-1 | Battery voltage, mV, unsigned big-endian |
| 2 | Low 4 bits: flags (1 float 24V present, 2 low battery, 4 fresh GPS fix, 8 no fix since power-up). High 4 bits: satellites, capped at 15 |
| 3-6 | Latitude x 1,000,000, signed big-endian |
| 7-10 | Longitude x 1,000,000, signed big-endian |

Details and examples: [`docs/payload-format.md`](docs/payload-format.md).

## Lessons learned

Things that cost real debugging time and are easy to miss:

1. **Transmit power in example code.** Many LMIC examples call `LMIC_setDrTxpow(DR_SF9, 14)`. The `14` is dBm, an EU-style limit. In US915 it cut data uplinks to a quarter of the power the joins used, so the node joined fine and then most data packets vanished. Use `KEEP_TXPOW`.
2. **US915 SF10 fits only 11 bytes.** The FCC 400 ms dwell limit caps DR0 (SF10) at 11 bytes of application payload. With a 12-byte payload, LMIC silently moved every packet up to SF9. Repacking the satellite count into the flags byte brought the payload to 11 bytes and unlocked SF10, about 2.5 dB more link budget.
3. **The network can change your data rate even with ADR off.** After the join, the network server sends a LinkADRReq (mainly for the channel mask) that also carries a data rate, and LMIC applies it. The firmware sets SF10 again before every send.
4. **The first uplink after a join can be empty.** At SF10 there is no room for both the MAC command answers and an 11-byte payload, so the first post-join uplink goes out as `fPort 0` with no data. Normal, and only once per join.
5. **ChirpStack's Events tab is live only.** It shows traffic that arrives while the tab is open, with no history. "Last seen: never" with no events usually means you opened it too late.
6. **An unconnected battery input reads about 0.79V, not 0V.** The ESP32 ADC bottoms out around 140 mV at the pin, which the divider scales to about 0.79V.
7. **EUI byte order.** LMIC wants DevEUI and JoinEUI least-significant byte first, which consoles do not show. The firmware takes the keys as plain hex strings, exactly as the console shows them, and reverses the EUIs itself, so there is no manual byte flipping.
8. **Indoor range is deceptive.** At a desk the node sat right at the edge of decoding (SNR around -16). Moving it near a window brought SNR up to about -1 at the same hotspot.

## Safety

This is a monitoring node, not a safety device. It should never replace a system's own float or level protection. Work on the target system de-energised, keep the 12V and 24V grounds separate, and fuse the battery feed.

## License

MIT. See [LICENSE](LICENSE).
