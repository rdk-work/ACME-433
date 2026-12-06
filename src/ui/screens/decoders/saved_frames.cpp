#include "ui/screens/decoders/saved_frames.h"

#include <cstdio>

#include "core/saved_frames.h"
#include "core/tx_spoof.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/screens/scan/decode_detail.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

constexpr size_t kVisibleRows = 4;

}  // namespace

void SavedFramesScreen::enter() {
    refresh();
}

void SavedFramesScreen::refresh() {
    m_status = core::listFrameFiles(m_sub, m_files);
    if (m_selection >= m_files.size()) m_selection = 0;
    if (m_top > m_selection) m_top = m_selection;
    render();
}

void SavedFramesScreen::update() {
    if (m_preview) {
        updateSubPreview();
        return;
    }
    if (m_detailOpen) {
        m_detailOpen = false;
        refresh();
    }

    for (auto ev = input::next(); ev.key != input::Key::kNone || ev.ascii; ev = input::next()) {
        if (!ev.press) continue;
        if (ev.key == input::Key::kBack || ev.key == input::Key::kEsc) {
            requestExit();
            return;
        }
        if (ev.ascii == 'r' || ev.ascii == 'R') {
            refresh();
            continue;
        }
        if (m_files.empty()) continue;
        if (ev.key == input::Key::kUp && m_selection > 0) {
            --m_selection;
        } else if (ev.key == input::Key::kDown && m_selection + 1 < m_files.size()) {
            ++m_selection;
        } else if (ev.key == input::Key::kEnter) {
            const auto& file = m_files[m_selection];
            if (m_sub) {
                m_status = core::loadSubFrame(file, m_subFrame);
                m_preview = !m_status;
                m_txStatus[0] = '\0';
                render();
                return;
            }
            core::RfDecoded report{};
            m_status = core::loadSavedFrame(file, report);
            if (!m_status) {
                m_detailOpen = true;
                screens().push(new DecodeDetailScreen(report));
                return;
            }
        } else {
            continue;
        }
        if (m_selection < m_top) m_top = m_selection;
        if (m_selection >= m_top + kVisibleRows) m_top = m_selection - kVisibleRows + 1;
        render();
    }
}

void SavedFramesScreen::updateSubPreview() {
    for (auto ev = input::next(); ev.key != input::Key::kNone || ev.ascii; ev = input::next()) {
        if (!ev.press) continue;
        if (ev.key == input::Key::kBack || ev.key == input::Key::kEsc) {
            m_preview = false;
            m_subFrame = {};
            render();
            return;
        }
        if (ev.ascii == 't' || ev.ascii == 'T') {
            const auto result = core::transmitOokPulses(
                m_subFrame.freqMhz, m_subFrame.pulses.data(), m_subFrame.pulses.size());
            snprintf(m_txStatus, sizeof(m_txStatus), "%s", result.status);
            render();
            return;
        }
    }
}

void SavedFramesScreen::render() {
    auto& sprite = draw::appSprite();
    sprite.fillScreen(kBg);
    draw::header(sprite, m_sub ? "RAW FILES" : "SAVED FRAMES");
    sprite.setFont(kFontBody);
    if (m_preview) {
        draw::textFit(sprite, kMarginX, 47, kScreenW - 2 * kMarginX,
                      m_files[m_selection].label.c_str(), kFg);
        char details[48];
        snprintf(details, sizeof(details), "%.3f MHz OOK   %u PULSES", m_subFrame.freqMhz,
                 static_cast<unsigned>(m_subFrame.pulses.size()));
        sprite.setFont(kFontSmall);
        draw::textFit(sprite, kMarginX, 72, kScreenW - 2 * kMarginX, details, kGrey);
        draw::textFit(sprite, kMarginX, 101, kScreenW - 2 * kMarginX, m_txStatus, kAccent);
        draw::hint(sprite, "T SEND  BACK");
        sprite.pushSprite(0, 0);
        return;
    }
    for (size_t i = 0; i < kVisibleRows && m_top + i < m_files.size(); ++i) {
        const size_t index = m_top + i;
        const bool selected = index == m_selection;
        const int32_t y = 41 + static_cast<int32_t>(i) * 18;
        if (selected) {
            sprite.fillRoundRect(kRowInset, y - 8, kScreenW - 2 * kRowInset, 16, kRadius, kCard);
            sprite.fillRect(kMarginX, y - 5, 3, 10, kAccent);
        }
        draw::textFit(sprite, kMarginX + 10, y, kScreenW - 2 * kMarginX - 10,
                      m_files[index].label.c_str(),
                      selected ? kAccent : kFg);
    }
    if (m_status || m_files.empty()) {
        sprite.setFont(kFontSmall);
        draw::textFit(sprite, kMarginX, 110, kScreenW - 2 * kMarginX,
                      m_status ? m_status : "NO FILES", kGrey);
    }
    draw::hint(sprite, "ENTER OPEN  R REFRESH  BACK");
    sprite.pushSprite(0, 0);
}

}  // namespace acme433::ui
