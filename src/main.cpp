/*
- ACME-433 - 433 MHz toolkit for M5Stack Cardputer ADV (rtl_433_ESP base).
- Adapted for M5Stack Cap CC1101 & NFC (U219).
- SPDX-License-Identifier: MIT
 */

#include <M5Cardputer.h>

#include "config.h"
#include "core/power.h"
#include "input/input.h"
#include "ui/screen.h"
#include "ui/screens/splash.h"

namespace {

void boardInit() {
    // Pull cap-header CS high so M5GFX identifies the Cardputer ADV.
    pinMode(acme433::pin::kCapCs, INPUT_PULLUP);
    delay(2);

    // M5Stack Cap U219: twarda izolacja układu NFC (ST25R3916) na SPI
    // oraz stan początkowy przełącznika antenowego RF_SW0 (LOW = 315/433 MHz).
#ifdef NFC_CS_PIN
    pinMode(NFC_CS_PIN, OUTPUT);
    digitalWrite(NFC_CS_PIN, HIGH);
#endif
#ifdef RF_SW0_PIN
    pinMode(RF_SW0_PIN, OUTPUT);
    digitalWrite(RF_SW0_PIN, LOW);
#endif

    auto cfg = M5.config();
    M5Cardputer.begin(cfg, /*enableKeyboard=*/false);

    // Cofnięcie rotacji o 90 stopni w lewo (z 1 na 0).
    // Jeśli obraz będzie do góry nogami, zmień 0 na 2.
    M5Cardputer.Display.setRotation(0);
    M5Cardputer.Display.setBrightness(255);
    // pushImage() reads raw RGB565 arrays; the panel's native byte
    // order is swapped, so bitmaps would render byte-swapped.
    M5Cardputer.Display.setSwapBytes(true);

    pinMode(acme433::pin::kKbInt, INPUT_PULLUP);
    acme433::input::init();
}

}  // namespace

void setup() {
    Serial.begin(115200);
    boardInit();

    Serial.printf("[%s] boot - version %s (Cap U219)\n", ACME433_NAME, ACME433_VERSION);

    // The CC1101 is brought up lazily by the first SCAN
    // tool, so boot stays fast and lean.

    acme433::ui::screens().push(new acme433::ui::SplashScreen);
}

void loop() {
    acme433::input::update();
    M5Cardputer.update();
    acme433::core::powerUpdate();
    acme433::ui::screens().update();
}
