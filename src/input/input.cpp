/*
 * ACME-433 - TCA8418 keyboard driver.
 *
 * The TCA8418 is driven over raw Wire (I2C0, SDA 8 / SCL 9) instead
 * of the M5Cardputer keyboard layer. Matrix coordinates are remapped
 * to the logical Cardputer layout, then translated to HID keycodes
 * through the M5Cardputer key map so Fn/Shift layers work.
 *
 * SPDX-License-Identifier: MIT
 */

#include "input/input.h"

#include <M5Cardputer.h>
#include <Wire.h>
#include <utility/Keyboard/Keyboard_def.h>

#include "config.h"

namespace acme433::input {
namespace {

// TCA8418 registers.
constexpr uint8_t kTcaAddr = 0x34;
constexpr uint8_t kRegCfg = 0x01;
constexpr uint8_t kRegIntStat = 0x02;
constexpr uint8_t kRegKeyCnt = 0x03;
constexpr uint8_t kRegKeyEvt = 0x04;
constexpr uint8_t kRegKpGpio1 = 0x1D;
constexpr uint8_t kRegKpGpio2 = 0x1E;

constexpr uint8_t kCfgKeIen = 0x01;  // key-event interrupt enable

constexpr uint8_t kQueueSize = 8;

bool    g_tcaOk = false;
bool    g_fnHeld = false;
bool    g_held[kKeyCount];
Event   g_queue[kQueueSize];
uint8_t g_head = 0;
uint8_t g_tail = 0;

void tcaWrite(uint8_t reg, uint8_t val) {
    Wire1.beginTransmission(kTcaAddr);
    Wire1.write(reg);
    Wire1.write(val);
    Wire1.endTransmission();
}

uint8_t tcaRead(uint8_t reg) {
    Wire1.beginTransmission(kTcaAddr);
    Wire1.write(reg);
    Wire1.endTransmission(false);
    Wire1.requestFrom(static_cast<uint8_t>(kTcaAddr), static_cast<uint8_t>(1));
    return Wire1.available() ? Wire1.read() : 0;
}

uint8_t tcaEventCount() {
    return tcaRead(kRegKeyCnt) & 0x0F;
}

uint8_t tcaGetEvent() {
    return tcaRead(kRegKeyEvt);
}

void tcaFlush() {
    while (tcaGetEvent() != 0) {
    }
    tcaWrite(kRegIntStat, 0x03);  // clear key + GPI interrupt flags
}

void enqueue(Event ev) {
    uint8_t next = (g_head + 1) % kQueueSize;
    if (next == g_tail) return;  // full - drop
    g_queue[g_head] = ev;
    g_head = next;
}

Key keyOf(KeyValue_t kv) {
    if (g_fnHeld) {
        switch (kv.value_third) {
            case KEY_ESCAPE:
                return Key::kEsc;
            case KEY_UP:
                return Key::kUp;
            case KEY_DOWN:
                return Key::kDown;
            case KEY_LEFT:
                return Key::kLeft;
            case KEY_RIGHT:
                return Key::kRight;
            default:
                break;
        }
    }
    switch (kv.value_first) {
        case ';':
            return Key::kUp;  // physical arrow cluster
        case '.':
            return Key::kDown;
        case ',':
            return Key::kLeft;
        case '/':
            return Key::kRight;
        case KEY_ENTER:
            return Key::kEnter;
        case KEY_BACKSPACE:
            return Key::kBack;
        case KEY_DELETE:
            return Key::kBack;
        case KEY_ESCAPE:
            return Key::kEsc;
        default:
            return Key::kNone;
    }
}

void handleEvent(uint8_t raw) {
    bool    press = (raw & 0x80) != 0;
    uint8_t code = (raw & 0x7F);
    if (code == 0) return;
    code--;

    // TCA8418 matrix coordinate -> logical Cardputer layout.
    uint8_t hwRow = code / 10;
    uint8_t hwCol = code % 10;
    uint8_t logCol = hwRow * 2 + (hwCol > 3 ? 1 : 0);
    uint8_t logRow = (hwCol + 4) % 4;
    if (logRow > 3 || logCol > 13) return;

    KeyValue_t kv = M5Cardputer.Keyboard.getKeyValue(
        Point2D_t{static_cast<int>(logCol), static_cast<int>(logRow)});

    if (kv.value_first == KEY_FN) {
        g_fnHeld = press;
        return;
    }

    Key key = keyOf(kv);
    if (key != Key::kNone) {
        g_held[static_cast<uint8_t>(key)] = press;
        if (press) {
            const char ascii = !g_fnHeld && (kv.value_first == '.' || kv.value_first == ',')
                                   ? kv.value_first : 0;
            enqueue(Event{key, ascii, true});
        }
        return;
    }
    if (press && kv.value_first >= 32 && kv.value_first < 127) {
        enqueue(Event{Key::kNone, static_cast<char>(kv.value_first), true});
    }
}

}  // namespace

void init() {
    Wire1.begin(pin::kI2cSda, pin::kI2cScl, 400000);

    Wire1.beginTransmission(kTcaAddr);
    g_tcaOk = (Wire1.endTransmission() == 0);
    if (!g_tcaOk) {
        Serial.println("[input] TCA8418 not found");
        return;
    }

    tcaWrite(kRegKpGpio1, 0x7F);  // 7 rows as key matrix
    tcaWrite(kRegKpGpio2, 0xFF);  // 8 cols as key matrix
    tcaFlush();
    tcaWrite(kRegCfg, tcaRead(kRegCfg) | kCfgKeIen);

    for (uint8_t i = 0; i < kKeyCount; i++) g_held[i] = false;
    Serial.println("[input] TCA8418 OK");
}

void update() {
    if (!g_tcaOk) return;

    // INT pin low means an event is pending; read the FIFO until empty.
    if (digitalRead(pin::kKbInt) == LOW) {
        while (uint8_t raw = tcaGetEvent()) handleEvent(raw);
        tcaWrite(kRegIntStat, 0x01);
    }
}

Event next() {
    if (g_head == g_tail) return {};
    Event ev = g_queue[g_tail];
    g_tail = (g_tail + 1) % kQueueSize;
    return ev;
}

bool isHeld(Key key) {
    return key < Key::kNone && g_held[static_cast<uint8_t>(key)];
}

void flush() {
    g_head = g_tail = 0;
    for (uint8_t i = 0; i < kKeyCount; i++) g_held[i] = false;
}

bool anyHeld() {
    for (uint8_t i = 0; i < kKeyCount; i++)
        if (g_held[i]) return true;
    return false;
}

}  // namespace acme433::input
