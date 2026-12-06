/*
- ACME-433 - 433 MHz toolkit for M5Stack Cardputer ADV
- Adapted for M5Stack Cap CC1101 & NFC (U219)
- SPDX-License-Identifier: MIT
 */

#pragma once

#define ACME433_NAME "ACME-433"
#define ACME433_VERSION "1.0.0-beta-u219"

// Stamp-S3A / Cardputer ADV pin map.
namespace acme433::pin {

// I2C0 - TCA8418 keyboard controller
inline constexpr int kI2cSda = 8;
inline constexpr int kI2cScl = 9;
inline constexpr int kKbInt = 11;

// Shared SPI bus (display, SD, cap-header radios)
inline constexpr int kSpiSck = 40;
inline constexpr int kSpiMosi = 14;
inline constexpr int kSpiMiso = 39;

// ---- M5Stack Cap CC1101 & NFC (U219) ----
// RF_SW1 is wired internally to CC1101 GDO2 (controlled via IOCFG2 register).
inline constexpr int kCc1101Cs = 5;
inline constexpr int kCc1101Gdo = 15;
inline constexpr int kRfSw0 = 13;
inline constexpr int kNfcCs = 6;
inline constexpr int kNfcIrq = 4;

// Aliases kept for compatibility with the original ECHO code
inline constexpr int kNrfCs = kNfcCs;
inline constexpr int kNrfCe = kNfcIrq;

// Misc
inline constexpr int kBattAdc = 10;  // battery divider sense
inline constexpr int kCapCs = 5;     // raised at boot for board detection (CC1101 CS)
inline constexpr int kCapBusy = 6;   // raised at boot for board detection (NFC CS)

}  // namespace acme433::pin
