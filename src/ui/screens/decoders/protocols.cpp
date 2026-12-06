/* SPDX-License-Identifier: MIT */
#include "ui/screens/decoders/protocols.h"

#include <M5Cardputer.h>
#include <algorithm>

#include "core/rf.h"
#include "core/weather_frame.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {
constexpr int kVisible = 5;
}

void ProtocolsScreen::enter() {
    m_count = core::rfProtocolCount(m_ook);
    m_nextDraw = millis();
    render();
}

void ProtocolsScreen::update() {
    input::Event ev;
    while ((ev = input::next()).key != input::Key::kNone || ev.ascii) {
        if (!ev.press) continue;
        int step;
        switch (ev.key) {
            case input::Key::kUp: step = -1; break;
            case input::Key::kDown: step = 1; break;
            case input::Key::kLeft: step = -kVisible; break;
            case input::Key::kRight: step = kVisible; break;
            case input::Key::kBack:
            case input::Key::kEsc: requestExit(); return;
            default: continue;
        }
        if (m_count == 0) continue;
        m_selected = std::clamp<int>(m_selected + step, 0, m_count - 1);
        if (m_selected < m_top) m_top = m_selected;
        if (m_selected >= m_top + kVisible) m_top = m_selected - kVisible + 1;
        render();
    }

    const uint32_t now = millis();
    if (now - m_nextDraw >= 66) {
        m_nextDraw = now;
        render();
    }
}

void ProtocolsScreen::render() const {
    auto& sprite = draw::appSprite();
    auto& d = sprite.getBuffer() ? static_cast<lgfx::LGFXBase&>(sprite)
                                 : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    d.fillScreen(kBg);
    draw::header(d, m_ook ? "OOK PROTOCOLS" : "FSK PROTOCOLS");
    char position[12];
    snprintf(position, sizeof(position), "%u/%u", m_count ? m_selected + 1 : 0, m_count);
    draw::chip(d, position, kScreenW - kMarginX, kTitleY);

    if (m_count == 0) {
        d.setFont(kFontBody);
        draw::textFit(d, kMarginX, 65, 216, "NO DECODERS AVAILABLE", kGrey);
    }
    const int end = std::min<int>(m_count, m_top + kVisible);
    const uint32_t frame = millis() / 66;
    for (int i = m_top; i < end; i++) {
        const auto protocol = core::rfProtocol(m_ook, i);
        const char* txModel = core::weatherTxModel(protocol.key);
        draw::row(d, 40 + (i - m_top) * 17, txModel ? txModel : protocol.name, i == m_selected,
                  txModel ? "EDIT/TX" : nullptr, frame);
    }
    draw::scrollbar(d, 234, 33, 85, m_count, kVisible, m_top);
    draw::hint(d, "UP/DOWN  LEFT/RIGHT PAGE  BACK");
    if (sprite.getBuffer()) sprite.pushSprite(0, 0);
}

}  // namespace acme433::ui
