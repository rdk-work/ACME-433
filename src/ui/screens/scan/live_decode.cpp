/*
 * ACME-433 - LIVE SCAN: live rtl_433 decode feed.
 *
 * A report summary and a two-column field grid. UP/DOWN flips between
 * entries (newest first),
 * ENTER opens the shown report's detail view, BACK stops the
 * receiver.
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/scan/live_decode.h"

#include <M5Cardputer.h>

#include "core/rf.h"
#include "core/weather_frame.h"
#include "core/settings.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/screens/scan/decode_detail.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

constexpr int32_t kCardX = kMarginX;
constexpr int32_t kCardW = kScreenW - 2 * kMarginX;
constexpr int32_t kHeroY = 32;
constexpr int32_t kHeroH = 34;
constexpr int32_t kLeftX = kCardX + 10;
constexpr int32_t kLeftW = kCardW - 93;
constexpr int32_t kRightX = kCardX + kCardW - 8;
constexpr int32_t kFieldGap = 4;
constexpr int32_t kFieldWidth = (kCardW - kFieldGap) / 2;

}  // namespace

void LiveDecodeScreen::enter() {
    core::rfStart();
    m_lastRender = 0;
    m_lastSignals = core::rfStats().signals;
    m_lastSignalAt = 0;
    m_sel = 0;
    render();
}

void LiveDecodeScreen::exit() {
    core::rfStop();
}

void LiveDecodeScreen::update() {
    core::rfLoop();

    const auto stats = core::rfStats();
    if (stats.signals != m_lastSignals) {
        m_lastSignals = stats.signals;
        m_lastSignalAt = millis();
    }

    const uint32_t now = millis();

    auto step = [&](int32_t delta) {
        const uint8_t n = core::rfDecodedCount();
        if (n == 0) return;
        int32_t t = (static_cast<int32_t>(m_sel) + delta) % n;
        if (t < 0) t += n;
        if (static_cast<uint8_t>(t) != m_sel) {
            m_sel = static_cast<uint8_t>(t);
            render();
        }
    };

    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (!ev.press) continue;
        m_repeatAt = now;
        if (ev.key == input::Key::kUp) {
            step(-1);
        } else if (ev.key == input::Key::kDown) {
            step(+1);
        } else if (ev.key == input::Key::kEnter) {
            core::RfDecoded report;
            if (core::rfDecoded(m_sel, report)) {
                screens().push(new DecodeDetailScreen(report));
                return;
            }
        } else if (ev.key == input::Key::kBack || ev.key == input::Key::kEsc) {
            requestExit();
            return;
        }
    }

    if (now - m_repeatAt >= 240) {
        if (input::isHeld(input::Key::kUp)) {
            m_repeatAt = now;
            step(-1);
        } else if (input::isHeld(input::Key::kDown)) {
            m_repeatAt = now;
            step(+1);
        }
    }

    if (now - m_lastRender >= 100) {
        m_lastRender = now;
        render();
    }
}

void LiveDecodeScreen::render() {
    lgfx::LGFX_Sprite& buf = draw::appSprite();
    lgfx::LGFXBase& d = buf.getBuffer()
                            ? static_cast<lgfx::LGFXBase&>(buf)
                            : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    d.fillScreen(kBg);
    draw::header(d, "LIVE SCAN");

    char chip[16];
    snprintf(chip, sizeof(chip), "%.2f %s",
             core::kFreqOptions[core::settings().freq],
             core::kModNames[core::settings().mod]);
    draw::chip(d, chip, kScreenW - kMarginX, kTitleY);

    const uint8_t n = core::rfDecodedCount();
    if (!core::rfActive() || n == 0) {
        draw::wave(d, 120, 52, millis() / 66);
        d.setFont(kFontHero);
        d.setTextColor(kFg);
        d.setTextDatum(lgfx::textdatum_t::middle_center);
        d.drawString(core::rfActive() ? "SCANNING" : "RX ERROR", 120, 84);
        d.setTextDatum(lgfx::textdatum_t::middle_left);
        draw::hint(d, "BACK");
        if (buf.getBuffer()) buf.pushSprite(0, 0);
        return;
    }

    if (m_sel >= n) m_sel = 0;
    core::RfDecoded report;
    if (!core::rfDecoded(m_sel, report)) {
        if (buf.getBuffer()) buf.pushSprite(0, 0);
        return;
    }
    const auto* e = &report;

    const uint32_t now = millis();
    const bool     flash = now - m_lastSignalAt < 300;

    d.fillRoundRect(kCardX, kHeroY, kCardW, kHeroH, kRadius, kCard);
    d.fillRoundRect(kCardX, kHeroY, 3, kHeroH, 1, flash ? kAccent : kDim);

    d.setFont(kFontBody);
    draw::textFit(d, kLeftX, kHeroY + 10, kLeftW, e->model, kFg);
    d.setFont(kFontSmall);
    draw::textFit(d, kLeftX, kHeroY + 24, kLeftW, e->protocol, kGrey);

    char rssi[10];
    snprintf(rssi, sizeof(rssi), "%d dB", e->rssi);
    d.setFont(kFontBody);
    draw::textFitR(d, kRightX - 29, kHeroY + 15, 53, rssi, kAccent);
    draw::rssiBars(d, kRightX, kHeroY + 22, e->rssi);

    d.setFont(kFontSmall);
    uint8_t field = 0;
    for (uint8_t i = 0; i < e->pairCount && field < 6; i++) {
        if (core::isWeatherWireField(e->pairs[i].key)) continue;
        const int32_t x = kCardX + (field % 2) * (kFieldWidth + kFieldGap);
        const int32_t y = 70 + (field / 2) * 17;
        d.fillRoundRect(x, y, kFieldWidth, 14, kRadius, kCard);
        draw::textFit(d, x + 5, y + 7, 62, e->pairs[i].key, kGrey);
        draw::textFitR(d, x + kFieldWidth - 5, y + 7, 32, e->pairs[i].val, kFg);
        ++field;
    }

    char pos[8];
    snprintf(pos, sizeof(pos), "%d/%u", m_sel + 1, n);
    d.setFont(kFontSmall);
    d.setTextColor(kDim);
    d.setTextDatum(lgfx::textdatum_t::middle_right);
    d.drawString(pos, kScreenW - kMarginX, kHintY);
    char msg[12];
    snprintf(msg, sizeof(msg), "MSG %ld",
             static_cast<long>(core::rfStats().messages));
    d.setTextDatum(lgfx::textdatum_t::middle_left);
    d.drawString(msg, kMarginX, kHintY);
    d.setTextDatum(lgfx::textdatum_t::middle_left);

    draw::hint(d, "ENTER  UP/DOWN  BACK");
    if (buf.getBuffer()) buf.pushSprite(0, 0);
}

}  // namespace acme433::ui
