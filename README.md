# ACME-433

Sub-GHz firmware for the **M5Stack Cardputer ADV** with the **Cap CC1101 (U219)**.

<p align="center">
  <img src="start.jpg" alt="ACME-433 splash screen" width="720">
</p>

## Features

- Scan and decode OOK/FSK, switch modes without restarting, and view live RSSI.
- Save decoded frames as JSON. Capture, transmit, and export OOK waveforms as Flipper RAW `.sub` files.
- Edit temperatures and send timed series for Nexus-TH, Rubicson, Auriol-AFW2A1, and Auriol-AHFL.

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
| **E** | Edit temperature on supported sensors |
| **T** / **X** | Transmit / export an OOK waveform |
| **R** | Run a series for 30, 60, or 180 seconds, with 4–6 frames per burst and a 2-second pause |

When both are available, **Received RAW** uses the captured signal and
**Encoder** uses the edited value. The last eight RAW captures are kept in
RAM. Export a capture to keep it after restart.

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
