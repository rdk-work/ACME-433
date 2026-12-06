/*
 * ACME-433 - SEEN DEVICES: latest report per device in this session.
 *
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/decoders/seen_devices.h"

#include <M5Cardputer.h>

#include "core/rf.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/screens/scan/decode_detail.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

constexpr int32_t kRowY0 = 42;
constexpr int32_t kRowPitch = 22;
constexpr int32_t kVisible = 4;
constexpr int32_t kNameX = kMarginX + 12;
constexpr int32_t kNameW = 165;
constexpr int32_t kTimeX = 186;
constexpr int32_t kPillX = 192;
constexpr int32_t kPillW = 36;

void agoLabel(char* out, size_t cap, uint32_t at) {
    const uint32_t s = (millis() - at) / 1000;
    if (s < 60) {
        snprintf(out, cap, "%luS", static_cast<unsigned long>(s));
    } else if (s < 3600) {
        snprintf(out, cap, "%luM", static_cast<unsigned long>(s / 60));
    } else {
        snprintf(out, cap, "%luH", static_cast<unsigned long>(s / 3600));
    }
}

}  // namespace

void SeenDevicesScreen::enter() {
    m_sel = 0;
    m_top = 0;
    m_lastRender = 0;
    render();
}

void SeenDevicesScreen::exit() {}

void SeenDevicesScreen::update() {
    const uint32_t now = millis();

    auto move = [&](int32_t delta) {
        const uint8_t count = core::rfSeenCount();
        if (count == 0) return;
        int32_t t = static_cast<int32_t>(m_sel) + delta;
        if (t < 0) t = 0;
        if (t > count - 1) t = count - 1;
        if (static_cast<uint8_t>(t) == m_sel) return;
        m_sel = static_cast<uint8_t>(t);
        if (m_sel < m_top) m_top = m_sel;
        if (m_sel >= m_top + kVisible) m_top = m_sel - kVisible + 1;
        render();
    };

    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (!ev.press) continue;
        m_repeatAt = now;
        if (ev.key == input::Key::kUp) {
            move(-1);
        } else if (ev.key == input::Key::kDown) {
            move(+1);
        } else if (ev.key == input::Key::kEnter) {
            core::RfSeen device;
            if (core::rfSeen(m_sel, device)) {
                screens().push(new DecodeDetailScreen(device.report));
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
            move(-1);
        } else if (input::isHeld(input::Key::kDown)) {
            m_repeatAt = now;
            move(+1);
        }
    }

    if (now - m_lastRender >= 250) {
        m_lastRender = now;
        render();
    }
}

void SeenDevicesScreen::render() {
    lgfx::LGFX_Sprite& buf = draw::appSprite();
    lgfx::LGFXBase& d = buf.getBuffer()
                            ? static_cast<lgfx::LGFXBase&>(buf)
                            : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    d.fillScreen(kBg);
    draw::header(d, "RECENT DEVICES");

    const uint8_t count = core::rfSeenCount();
    char          chip[12];
    snprintf(chip, sizeof(chip), "%u", count);
    draw::chip(d, chip, kScreenW - kMarginX, kTitleY);

    if (count == 0) {
        draw::wave(d, 120, 62, millis() / 66);
        d.setFont(kFontBody);
        d.setTextColor(kGrey);
        d.setTextDatum(lgfx::textdatum_t::middle_center);
        d.drawString("NO DEVICES YET", 120, 90);
        d.setFont(kFontSmall);
        d.setTextColor(kDim);
        d.drawString("START A LIVE SCAN TO LOG DEVICES", 120, 106);
        d.setTextDatum(lgfx::textdatum_t::middle_left);
        draw::hint(d, "BACK");
        if (buf.getBuffer()) buf.pushSprite(0, 0);
        return;
    }

    if (m_sel >= count) m_sel = count - 1;
    if (m_sel < m_top) m_top = m_sel;
    if (m_sel >= m_top + kVisible) m_top = m_sel - kVisible + 1;

    const uint32_t frame = millis() / 66;
    const uint8_t  last = count < m_top + kVisible ? count : m_top + kVisible;
    for (uint8_t i = m_top; i < last; i++) {
        const int32_t       y = kRowY0 + (i - m_top) * kRowPitch;
        core::RfSeen e;
        if (!core::rfSeen(i, e)) continue;
        const bool          sel = i == m_sel;

        if (sel) {
            d.fillRoundRect(kRowInset, y - kBarHalf + 1,
                            kScreenW - 2 * kRowInset - 8, kBarHalf * 2 - 2,
                            kRadius, kCard);
            d.fillRect(kMarginX, y - 5, 3, 10, kAccent);
        }

        d.setFont(kFontBody);
        draw::marquee(d, kNameX, y, kNameW, e.report.model, sel ? kAccent : kGrey,
                      sel ? frame : 0);

        char identity[56];
        if (e.channel[0]) {
            snprintf(identity, sizeof(identity), "ID %s   CH %s", e.id[0] ? e.id : "-", e.channel);
        } else {
            snprintf(identity, sizeof(identity), "ID %s", e.id[0] ? e.id : "-");
        }
        char ago[6];
        agoLabel(ago, sizeof(ago), e.report.time);
        d.setFont(kFontSmall);
        draw::textFit(d, kNameX, y + 9, 130, identity, kDim);
        d.setTextColor(sel ? kGrey : kDim);
        d.setTextDatum(lgfx::textdatum_t::middle_right);
        d.drawString(ago, kTimeX, y + 9);

        char n[6];
        snprintf(n, sizeof(n), "%lu", static_cast<unsigned long>(e.count));
        d.fillRoundRect(kPillX, y - 8, kPillW, 16, 8, kAccent);
        d.setTextColor(kOnAccent);
        d.setTextDatum(lgfx::textdatum_t::middle_center);
        d.drawString(n, kPillX + kPillW / 2, y);
        d.setTextDatum(lgfx::textdatum_t::middle_left);
    }

    draw::scrollbar(d, 234, 34, 84, count, kVisible, m_top);

    draw::hint(d, "ENTER OPEN   UP/DOWN   BACK");
    if (buf.getBuffer()) buf.pushSprite(0, 0);
}

}  // namespace acme433::ui
