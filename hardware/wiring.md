# Wiring

The PDF schematic ([`schematic/field-node-schematic.pdf`](schematic/field-node-schematic.pdf)) is the wiring reference. This page summarises it.

## System assumptions

1. The float is a switch in the 24V circuit (the output of a 12V to 24V converter). The node reports whether 24V reaches the float input.
2. The 12V battery negative is **not** connected to the 24V converter negative, and the node keeps it that way. Node ground is the battery negative. Only the opto-isolator crosses to the 24V side.
3. The GPS module needs sky view, so it sits outside any metal panel on a short 3-wire cable.
4. The system is stationary, so the node sends the last known position if a fresh fix is not available.

## Board pins (LilyGO T3 V1.6.1)

| Function | Board pin (silkscreen) | Connects to |
|---|---|---|
| Power in | 5V and GND | LM2596 output, set to 5.0V before connecting. GND is the battery negative |
| Battery sense | GPIO36 (`S_VP`) | Junction of 100k (to battery +) and 22k (to GND), with 100 nF to GND |
| Float input | GPIO4 (`IO4`) | PC817 pin 4 (collector). Pin 3 (emitter) to GND. 10k pull-up (R4) to 3V3 |
| GPS data | GPIO34 (`IO34`) | GPS module **TX** pin. Input-only pin, fine for receiving |
| GPS power switch | GPIO25 (`IO25`) | Gate of Q1, LOW = on, 100k (R5) to 3V3. Also drives the onboard green LED |
| GPS power | 3V3 via Q1, or 5V direct | GPS VCC. GPS GND to board GND |

The GPS module's RX pin is not connected. The ESP32 only listens.

LoRa radio pins are wired on the board: SCK 5, MISO 19, MOSI 27, CS 18, RST 23, DIO0 26, DIO1 33, DIO2 32. The OLED is on I2C, SDA 21 and SCL 22.

## Circuits

**Power feed.** Take battery positive straight from the battery terminals, not the solar controller's load output, so a low-voltage cutoff cannot switch the node off. Run it through a 1A fuse to the LM2596 input, and battery negative to the other input. Put the SMBJ18A TVS diode (D2) across the input after the fuse, band to positive. Set the buck output to 5.0V on a meter before connecting the board.

**Battery divider.** 100k over 22k scales 14.7V (a charging battery) to 2.65V, below the roughly 3.1V the ADC can read at 11 dB attenuation. It draws about 0.1 mA. Calibrate once against a multimeter: if the meter reads 12,600 mV and the node reports 12,450, set `BATT_CAL` to 12600 / 12450 = 1.012.

**Float input (isolated).** On the 24V side, run 24V+ from the converter through the float contact and a 6.8k resistor to PC817 pin 1, and connect pin 2 back to the converter's negative (not the node's ground). A 1N4148 across pins 1 and 2, band on the pin 1 side, protects the LED if the wiring is reversed. About 3.4 mA flows through the LED, well inside the PC817's ratings, and pulls GPIO4 LOW whenever 24V reaches the float input.

**GPS power switch (optional).** Q1 (IRLML6402, P-channel) has its source on 3V3, drain to GPS VCC, and gate on GPIO25 with R5 (100k) to 3V3, so the GPS stays off in deep sleep. On a unit with solar charging you can skip Q1 and R5 and feed GPS VCC from 5V directly. The always-on GPS draws roughly 40 to 50 mA but keeps its fix.

## Programming safety

Never connect USB and the buck converter's 5V at the same time. Unplug the buck's 5V wire from the board while USB is attached, but keep battery negative to GND so the battery reading still works.

## Install checklist

- With the system de-energised, confirm with a meter that the 12V battery negative and the 24V converter negative are open circuit to each other.
- Fuse the battery feed at 1A, straight from the battery terminals.
- Mount the LoRa antenna outside the enclosure, vertical and as high as practical, using an SMA bulkhead pigtail (plain SMA, not RP-SMA).
- Keep the GPS module outside metal with its antenna facing up.
- Measure total current draw before relying on the solar and battery budget.
