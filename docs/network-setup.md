# Network and dashboard setup

The node uses hosted services only, so there is no gateway or server to run:

**Node → Helium hotspots → MeteoScientific console (ChirpStack) → HTTP webhook → Datacake**

Screen names below may differ slightly as the consoles change.

## 1. MeteoScientific console

[console.meteoscientific.com](https://console.meteoscientific.com) is a hosted ChirpStack network server on Helium. It runs on prepaid data credits ($0.0001 each, with a small free allowance on signup). One uplink of this node uses one credit.

**Device profile**

| Setting | Value |
|---|---|
| Region | US915, sub-band 2 (channels 8-15), shown as `us915_1` |
| MAC version | LoRaWAN 1.0.3 |
| Regional parameters | RP002-1.0.3, or the closest match |
| Join | OTAA |
| Class | A |
| Codec | None (Datacake decodes) |

**Device**

1. Create an application, then add a device to it with the profile above.
2. Let the console generate a DevEUI, or enter your own 16 hex characters.
3. Generate the AppKey on the device's keys page. Use the JoinEUI the console shows, or all zeros if it has none.
4. Paste the three values into `secrets.h` (test sketch) or `credentials.h` (production firmware) exactly as shown. The firmware handles byte order.

**Checking traffic.** Open the device's **Events** tab before the node sends: it only shows live traffic. A `join` event has a `devAddr` and no data. An `up` event has `fCnt`, `fPort`, `data` (base64) and `rxInfo` with RSSI and SNR for each hotspot that heard it.

## 2. Datacake

1. Add a new **LoRaWAN** device and choose **ChirpStack** as the network server. Enter the DevEUI.
2. "Downlinks not configured" can be ignored: the node does not use downlinks.
3. Paste [`decoder/datacake-decoder.js`](../decoder/datacake-decoder.js) into the payload decoder, replacing everything in the box. Test it with `31387501C0F9FAFA211B44` on port 1.
4. Create these fields:

| Identifier | Type |
|---|---|
| `BATTERY_12V` | Float |
| `FLOAT_24V_PRESENT` | Boolean or integer |
| `LOW_BATTERY` | Boolean or integer |
| `GPS_FRESH` | Boolean or integer |
| `SATELLITES` | Integer |
| `LOCATION` | Location |

5. Copy the uplink webhook URL Datacake shows for ChirpStack.

## 3. Connect the two

In MeteoScientific: **Application → Integrations → HTTP → Add**.

- **Payload encoding:** JSON (not Protobuf)
- **Event endpoint URL:** the Datacake webhook URL
- **Headers:** none

Send an uplink and watch the device's **Debug** tab in Datacake for the packet and any decode or field errors.

## Suggested dashboard and alerts

- Map tile for `LOCATION`, gauge for `BATTERY_12V` (10 to 15V), status tile for `FLOAT_24V_PRESENT`, last-seen tile.
- Alerts: battery below 11.8V, float changes state, no data for 2 hours.

## Signal quality

For a permanent install, watch RSSI and SNR in the console while you try mounting spots. At SF10 the radio can decode down to about -15 dB SNR, so aim for SNR above 0 dB for a reliable link. Antenna height and a clear view matter more than antenna gain.
