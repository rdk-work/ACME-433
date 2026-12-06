/*
 * ACME-433 - SIGNAL SCOPE: live RSSI strip chart.
 *
 * A rolling chart of the background RSSI level sampled at ~10 Hz.
 * The amber trace is the current RSSI, the dashed line the
 * auto-calibrated signal threshold, so bursts of RF activity show up
 * as spikes. BACK stops the receiver.
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/scan/signal_scope.h"

#include <M5Cardputer.h>

#include "core/rf.h"
#include "core/settings.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

constexpr int32_t kPlotX = kMarginX;
constexpr int32_t kPlotW = kScreenW - 2 * kMarginX;
constexpr int32_t kPlotY0 = 40;     // top of the plot
constexpr int32_t kPlotH = 76;      // plot height
constexpr int32_t kRssiTop = -40;   // chart ceiling
constexpr int32_t kRssiBot = -110;  // chart floor

}  // namespace

void SignalScopeScreen::enter() {
    core::rfStart();
    m_head = 0;
    for (uint16_t i = 0; i < 240; ++i) {
        m_samples[i] = kRssiBot + 20;  // mid-chart until real samples land
    }
    m_lastRender = 0;
    render();
}

void SignalScopeScreen::exit() {
    core::rfStop();
}

void SignalScopeScreen::update() {
    core::rfLoop();

    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (ev.press &&
            (ev.key == input::Key::kBack || ev.key == input::Key::kEsc ||
             ev.key == input::Key::kEnter)) {
            requestExit();
            return;
        }
    }

    const uint32_t now = millis();
    if (now - m_lastRender >= 100) {
        m_lastRender = now;
        m_samples[m_head] = static_cast<int16_t>(core::rfStats().currentRssi);
        m_head = static_cast<uint8_t>((m_head + 1) % 240);
        render();
    }
}

void SignalScopeScreen::render() {
    lgfx::LGFX_Sprite& buf = draw::appSprite();
    lgfx::LGFXBase& d = buf.getBuffer()
                            ? static_cast<lgfx::LGFXBase&>(buf)
                            : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    d.fillScreen(kBg);
    draw::header(d, "SIGNAL SCOPE");

    char chip[12];
    snprintf(chip, sizeof(chip), "RSSI %d", core::rfStats().currentRssi);
    draw::chip(d, chip, kScreenW - kMarginX, kTitleY);

    if (core::rfActive()) {
        auto yOf = [](int32_t rssi) {
            int32_t t = (rssi - kRssiBot) * kPlotH / (kRssiTop - kRssiBot);
            if (t < 0) t = 0;
            if (t > kPlotH) t = kPlotH;
            return kPlotY0 + (kPlotH - t);
        };

        // Axis.
        d.fillRect(kPlotX, kPlotY0 + kPlotH, kPlotW, 1, kDim);
        d.fillRect(kPlotX, kPlotY0, 1, kPlotH, kDim);
        d.setFont(kFontSmall);
        d.setTextColor(kDim);
        d.setTextDatum(lgfx::textdatum_t::top_left);
        d.drawString("-40", kPlotX + 4, kPlotY0 + 2);
        d.setTextDatum(lgfx::textdatum_t::bottom_left);
        d.drawString("-110", kPlotX + 4, kPlotY0 + kPlotH - 2);

        // Signal threshold (dashed).
        const int32_t ty = yOf(core::rfStats().threshold);
        for (int32_t x = kPlotX; x < kPlotX + kPlotW; x += 6) {
            d.fillRect(x, ty, 3, 1, kDim);
        }

        // Trace, newest at the right edge.
        for (int32_t i = 1; i < 240; i++) {
            const int32_t x1 = kPlotX + kPlotW - 1 -
                               static_cast<int32_t>(i - 1) * kPlotW / 240;
            const int32_t x2 =
                kPlotX + kPlotW - 1 - static_cast<int32_t>(i) * kPlotW / 240;
            const int32_t y1 = yOf(m_samples[(m_head + 240 - i) % 240]);
            const int32_t y2 = yOf(m_samples[(m_head + 240 - i - 1) % 240]);
            d.drawLine(x1, y1, x2, y2, i < 40 ? kAccent : kDim);
        }

        d.setTextDatum(lgfx::textdatum_t::top_left);
        d.setTextColor(kDim);
        d.setFont(kFontSmall);
        char thr[16];
        snprintf(thr, sizeof(thr), "THR %d", core::rfStats().threshold);
        d.drawString(thr, kPlotX + 4, kPlotY0 + 16);
    } else {
        d.setTextColor(kGrey);
        d.setTextDatum(lgfx::textdatum_t::middle_center);
        d.drawString("CHECK THE CAP CC1101", 120, 78);
        d.setTextDatum(lgfx::textdatum_t::middle_left);
    }

    draw::hint(d, "BACK");
    if (buf.getBuffer()) buf.pushSprite(0, 0);
}

}  // namespace acme433::ui
