# ACME-433

Sub-GHz firmware for the **M5Stack Cardputer ADV** with the **Cap CC1101 (U219)**.

<p align="center">
  <img src="start.jpg" alt="ACME-433 splash screen" width="720">
</p>

## Features

- Scan and decode OOK/FSK, switch modes without restarting, and view live RSSI.
- Save decoded frames as JSON. Capture, transmit, and export OOK waveforms as Flipper RAW `.sub` files.
- Edit supported weather readings and send them once or in a timed series.

## Build and flash

Use [PlatformIO](https://platformio.org).

```bash
pio run -e cardputer-adv
pio run -e cardputer-adv -t upload
```

## Controls

**Up/Down** moves, **Enter** opens, and **Del** goes back or stops a series. In
**Settings**, use **Left/Right** to change frequency or modulation.

| Key | Frame action |
|---|---|
| **S** | Save decoded fields to JSON |
| **E** | Open the weather field editor for a supported frame |
| **T** / **X** | Transmit / export an OOK waveform |
| **R** | Run a series for 30, 60, or 180 seconds, with model-specific burst sizes and a 2-second pause |

When both are available, **Received RAW** uses the captured signal and
**Encode current fields** uses the values in the editor. The last eight RAW captures are kept in
RAM. Export a capture to keep it after restart.

## Weather editor

Use **Up/Down** to select a field and **Left/Right** to adjust it. Press
**Enter** to type an exact number or toggle the battery flag. **S** saves the
current fields to JSON for later editing.

| Editable fields | Decoded models |
|---|---|
| Temperature, battery, channel | Nexus-T, Rubicson-Temperature, TFA-Pool |
| Temperature, humidity, battery, channel | Nexus-TH, Auriol-AFW2A1, Auriol-AHFL, TFA-TwinPlus, Prologue-TH, GT-WT02, GT-WT03, Esperanza-EWS, Bresser-3CH, Auriol-HG02832, LaCrosse-TX141THBv2, TFA-303221 |
| Temperature, battery, accumulated rain | Fineoffset-WH0530 |

Fields appear when the sensor reports them. TFA-TwinPlus, TFA-Pool,
Esperanza-EWS and Bresser-3CH require a frame received with this firmware
to preserve the original protocol flags when encoding.

## SD card paths

| Data | Path |
|---|---|
| Settings | `/acme/config.cfg` |
| Saved JSON frames | `/acme/saved/` |
| RAW files | `/acme/sub/` |

The firmware creates folders as needed. Open a file in **Library → RAW Files**
and press **T**. It accepts Flipper SubGhz **RAW v1** with an **OOK 270** or
**OOK 650** preset, up to 4,096 pulses and 2 seconds per file. Put compatible
files directly in `/acme/sub/`. [FlipperZero-Subghz-DB](https://github.com/Zero-Sploit/FlipperZero-Subghz-DB)
is an external collection of `.sub` files.

## Credits and licenses

ACME-433 continues the ECHO project. The application source is [MIT](LICENSE).
The receiver uses [rtl_433_ESP](https://github.com/NorthernMan54/rtl_433_ESP),
based on [rtl_433](https://github.com/merbanan/rtl_433). See the vendored
[GPL v3](lib/rtl_433_ESP/LICENSE.txt), [LGPL v3](lib/rtl_433_ESP/COPYING.LESSER),
and [rtl_433 GPL v2](lib/rtl_433_ESP/src/rtl_433/COPYING) texts and source notices.
