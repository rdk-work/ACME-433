# ACME-433

<p align="center">
  <img src="start.jpg" alt="ACME-433 splash screen" width="720">
</p>

ACME-433 is an RF toolkit for the M5Stack Cardputer ADV with the Cap CC1101
(U219). It uses the [rtl_433_ESP](https://github.com/NorthernMan54/rtl_433_ESP)
decoder set and shows decoded reports on the 240 × 135 display.

## Features

- Live rtl_433 decode feed with per-report detail view
- RSSI strip chart with auto-calibrated signal threshold
- Session log of seen device models with report counts
- Change receive frequency and switch between OOK and FSK without restarting
- Save decoded frames to JSON and export supported OOK waveforms to Flipper RAW `.sub`
- Transmit captured or generated OOK waveforms and run timed series for supported weather sensors
- Settings persisted to `/acme/config.cfg` on the SD card
- Backlight dim/off idle timers

## Build & flash

Requires [PlatformIO](https://platformio.org). The CC1101 shares the FSPI
bus with the SD card; no wiring changes are needed.

```bash
pio run -e cardputer-adv
pio run -e cardputer-adv -t upload
pio device monitor -e cardputer-adv
```

## Usage

```
Splash -> home menu (Scan / Library / Protocols / Settings)
```

| Suite    | Tool            | Description                             |
|----------|-----------------|-----------------------------------------|
| Scan | Live Scan | Live rtl_433 decode view |
| | Recent Devices | Devices decoded this session |
| | Signal Scope | Live RSSI strip chart |
| Library | Saved Frames | Decoded JSON frames on the SD card |
| | RAW Files | Flipper RAW/OOK files on the SD card |
| Protocols | OOK Protocols / FSK Protocols | Supported receive protocol lists |
| Settings | Frequency / Modulation | Receive band and OOK/FSK selection |
| | Dim Display / Display Off | Backlight idle timers |

Use Up/Down to move through the home menu or a list and Enter to open the
highlighted item. The home menu shows the selected frequency and modulation
at the bottom. In Settings, use Left/Right to change a value. Del goes back
or stops a weather series.

### Frame actions

Open a report from **Scan → Live Scan**, **Scan → Recent Devices**, or
**Library → Saved Frames**.

| Key | Action |
|---|---|
| **S** | Save decoded fields as JSON, including the edited temperature when available. |
| **E** | Edit the temperature on a supported sensor. Press Enter to apply it. |
| **T** | Transmit the selected OOK waveform. |
| **X** | Export the selected OOK waveform as a Flipper RAW `.sub` file. |
| **R** | Configure a timed series for a sensor with a temperature encoder. |

When both sources are available, **T** and **X** offer **Received RAW**, which
uses the captured pulses, and **Encoder**, which generates a waveform from
the current temperature and decoded fields. For example, if you receive
22.5°C and edit it to 40.0°C, **Received RAW** uses 22.5°C and **Encoder**
uses 40.0°C.

Temperature editing is supported for **Nexus-TH**, **Rubicson-Temperature**,
**Auriol-AFW2A1**, and **Auriol-AHFL**. A decoded OOK device such as the Dooya
DC1602 can use **T** and **X** while its received pulses are available.
Decoded FSK frames can be saved as JSON.

### RAW files

**Library → RAW Files** lists saved `.sub` files. Press Enter to view the
frequency and pulse count, then **T** to transmit. ACME-433 accepts Flipper
SubGhz RAW v1 with the OOK 270 or OOK 650 preset, up to 4,096 pulses and
2 seconds of total waveform time. Each `RAW_Data:` line can contain up to
512 alternating pulse values, with an absolute limit of 32,767 μs per value.

ACME-433 keeps the eight most recent usable OOK captures in memory, up to
1,024 pulse values per capture. Receive the signal again if its capture has
expired. Export it with **X** to keep the waveform across restarts. A JSON
save preserves only the decoded fields.

[FlipperZero-Subghz-DB](https://github.com/Zero-Sploit/FlipperZero-Subghz-DB)
is an external collection of Flipper Zero `.sub` files. Copy compatible
RAW v1 files with an OOK 270 or OOK 650 preset directly into `/acme/sub/`
on the SD card. The extension alone does not determine compatibility.

### Timed weather series

Open a supported sensor, set the temperature, and press **R**. Choose
**30, 60, or 180 seconds** and **4–6 identical frames per burst**, then press
Enter. The temperature stays fixed and the firmware waits **2 seconds**
after each burst. **Del** stops the series early. ACME-433 resumes reception
if it was active before the series.

### Switching between OOK and FSK

Select **Settings → Modulation**, choose **OOK** or **FSK** with Left/Right,
then return to **Scan → Live Scan**. The receiver uses the selected
modulation and the decoder uses the matching protocol set. The scan header
shows the active frequency and modulation.

### SD card paths

ACME-433 creates the directories it needs on the SD card when it first
saves settings, saves a frame, or exports a RAW file.

| Data | Current path | Earlier ECHO path |
|---|---|---|
| Settings | `/acme/config.cfg` | `/echo.cfg` |
| Saved frames | `/acme/saved/` | `/echo/saved/` |
| RAW files | `/acme/sub/` | `/echo/sub/` |

Library lists both locations and marks entries from the earlier folders
with `[OLD]`. Settings load from the ACME-433 configuration or its backup,
with `/echo.cfg` as a fallback. New saves go to `/acme`.

## Layout

```
include/config.h          hardware pins, build constants
lib/rtl_433_ESP/          vendored rtl_433_ESP (GPL-3.0)
partitions/               8MB partition table
src/main.cpp              boot, screen manager glue
src/core/                 power, settings, SD storage, RF wrapper
src/input/                TCA8418 keyboard driver
src/ui/                   design system + screens
  theme.h                 palette, screen metrics, fonts
  draw.h/.cpp             shared screen header, hints, rows, and signal indicators
  assets/                 generated bitmaps (icons, splash)
  screens/                splash, home menu, settings, tools
start.jpg                 source artwork for the startup screen
```

## Licenses

- ACME-433 continues the ECHO project. The application source is MIT licensed.
  See [LICENSE](LICENSE) for the original copyright notice.
- `lib/rtl_433_ESP/` (decoder core + RadioLib transceiver wrapper) is
  vendored from [rtl_433_ESP](https://github.com/NorthernMan54/rtl_433_ESP),
  GPL-3.0, based on [rtl_433](https://github.com/merbanan/rtl_433).
  See the included [GPL v3](lib/rtl_433_ESP/LICENSE.txt),
  [LGPL v3](lib/rtl_433_ESP/COPYING.LESSER), and
  [rtl_433 GPL v2](lib/rtl_433_ESP/src/rtl_433/COPYING) texts
  alongside the notices in the source files.
