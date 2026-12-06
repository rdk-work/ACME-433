/*
 * ACME-433 - lists of tools for the home tiles.
 * SPDX-License-Identifier: MIT
 */

#include "ui/screens/tool_menu.h"

#include <M5Cardputer.h>

#include "input/input.h"
#include "ui/draw.h"
#include "ui/screens/decoders/protocols.h"
#include "ui/screens/decoders/saved_frames.h"
#include "ui/screens/decoders/seen_devices.h"
#include "ui/screens/scan/live_decode.h"
#include "ui/screens/scan/signal_scope.h"

namespace acme433::ui {
namespace {

struct Tool {
    const char* name;
    const char* description;
    Screen* (*open)();
};

constexpr Tool kScan[] = {
    {"Live Scan", "Decode incoming signals", []() -> Screen* { return new LiveDecodeScreen; }},
    {"Recent Devices", "Review this session", []() -> Screen* { return new SeenDevicesScreen; }},
    {"Signal Scope", "Watch live signal strength", []() -> Screen* { return new SignalScopeScreen; }},
};
constexpr Tool kLibrary[] = {
    {"Saved Frames", "Open a decoded JSON frame", []() -> Screen* { return new SavedFramesScreen; }},
    {"RAW Files", "Open and transmit a .sub", []() -> Screen* { return new SavedFramesScreen(true); }},
};
constexpr Tool kProtocols[] = {
    {"OOK Protocols", "Browse OOK decoders", []() -> Screen* { return new ProtocolsScreen(true); }},
    {"FSK Protocols", "Browse FSK decoders", []() -> Screen* { return new ProtocolsScreen(false); }},
};

struct ToolList {
    const Tool* entries;
    size_t count;
};

ToolList toolsFor(core::Tab tab) {
    switch (tab) {
        case core::Tab::kLibrary:
            return {kLibrary, sizeof(kLibrary) / sizeof(*kLibrary)};
        case core::Tab::kProtocols:
            return {kProtocols, sizeof(kProtocols) / sizeof(*kProtocols)};
        default:
            return {kScan, sizeof(kScan) / sizeof(*kScan)};
    }
}

constexpr uint32_t kRepeatMs = 240;

}  // namespace

void ToolMenuScreen::enter() {
    render();
}

void ToolMenuScreen::move(int direction) {
    const int next = m_selected + direction;
    if (next < 0 || static_cast<size_t>(next) >= toolsFor(m_tab).count) return;
    m_selected = static_cast<uint8_t>(next);
    render();
}

void ToolMenuScreen::update() {
    if (m_childOpen) {
        m_childOpen = false;
        render();
    }

    const uint32_t now = millis();
    for (auto event = input::next(); event.key != input::Key::kNone || event.ascii; event = input::next()) {
        if (!event.press) continue;
        switch (event.key) {
            case input::Key::kUp:
            case input::Key::kDown:
                m_repeatAt = now;
                move(event.key == input::Key::kUp ? -1 : 1);
                break;
            case input::Key::kEnter:
                m_childOpen = true;
                screens().push(toolsFor(m_tab).entries[m_selected].open());
                return;
            case input::Key::kBack:
            case input::Key::kEsc:
                requestExit();
                return;
            default:
                break;
        }
    }
    const bool up = input::isHeld(input::Key::kUp);
    const bool down = input::isHeld(input::Key::kDown);
    if (up != down && now - m_repeatAt >= kRepeatMs) {
        m_repeatAt = now;
        move(up ? -1 : 1);
    }
}

void ToolMenuScreen::render() const {
    auto& sprite = draw::appSprite();
    lgfx::LGFXBase& target = sprite.getBuffer() ? static_cast<lgfx::LGFXBase&>(sprite)
                                               : static_cast<lgfx::LGFXBase&>(M5Cardputer.Display);
    target.fillScreen(kBg);
    draw::header(target, core::tabName(m_tab));

    const auto list = toolsFor(m_tab);
    for (size_t i = 0; i < list.count; ++i) {
        const auto& tool = list.entries[i];
        const int32_t y = 34 + static_cast<int32_t>(i) * 28;
        const bool selected = i == m_selected;
        constexpr int32_t width = kScreenW - 2 * kMarginX;
        target.fillRoundRect(kMarginX, y, width, 25, kRadius, selected ? kHeader : kCard);
        target.drawRoundRect(kMarginX, y, width, 25, kRadius, selected ? kAccent : kLine);
        target.setFont(kFontBody);
        draw::textFit(target, kMarginX + 9, y + 8, width - 35, tool.name, selected ? kAccent : kFg);
        target.setFont(kFontSmall);
        draw::textFit(target, kMarginX + 9, y + 19, width - 35, tool.description, kGrey);
        if (selected) {
            constexpr int32_t tip = kScreenW - kMarginX - 9;
            target.drawLine(tip - 4, y + 7, tip, y + 12, kAccent);
            target.drawLine(tip, y + 12, tip - 4, y + 17, kAccent);
        }
    }
    draw::hint(target, "UP/DOWN    ENTER OPEN    DEL BACK");
    if (sprite.getBuffer()) sprite.pushSprite(0, 0);
}

}  // namespace acme433::ui
