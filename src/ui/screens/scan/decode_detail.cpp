/*
- ACME-433 - DECODE DETAIL: decoded frame details and weather sensor editor.
- SPDX-License-Identifier: MIT
 */

#include "ui/screens/scan/decode_detail.h"

#include <M5Cardputer.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "core/power.h"
#include "core/rf.h"
#include "core/saved_frames.h"
#include "core/tx_spoof.h"
#include "core/weather_frame.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

// Bresser emits up to fifteen rows, each with four sync pulses and forty data bits.
constexpr size_t  kMaxPulses = 15 * (4 + 40) * 2;
int32_t           g_pulseBuf[kMaxPulses];
constexpr uint8_t kVisibleRows = 3;
constexpr uint16_t kSeriesSeconds[] = {30, 60, 180};
constexpr uint8_t kSeriesDurationCount = sizeof(kSeriesSeconds) / sizeof(kSeriesSeconds[0]);
constexpr uint32_t kBurstGapMs = 2000;

bool reached(uint32_t now, uint32_t deadline) {
    return static_cast<int32_t>(now - deadline) >= 0;
}

bool stopPressed() {
    for (auto ev = input::next(); ev.key != input::Key::kNone || ev.ascii; ev = input::next()) {
        if (ev.press && (ev.key == input::Key::kEsc || ev.key == input::Key::kBack)) return true;
    }
    return false;
}

}  // namespace

bool DecodeDetailScreen::isReceiveOnly() const {
    return m_weatherCount == 0;
}


void DecodeDetailScreen::setStatus(const char* msg) {
    snprintf(m_txStatus, sizeof(m_txStatus), "%s", msg);
    m_statusUntilMs = millis() + 3500;
}

float DecodeDetailScreen::frameFrequency() const {
    return m_e.freq > 100.0f ? m_e.freq : core::rfCurrentFrequency();
}

void DecodeDetailScreen::useFrame(bool exportRaw, bool captured) {
    const int32_t* pulses = g_pulseBuf;
    size_t count = 0;
    if (captured) {
        pulses = m_capture.get();
        count = m_captureCount;
    } else {
        count = core::buildWeatherPulses(m_e, g_pulseBuf, kMaxPulses);
    }
    if (!count) {
        setStatus(captured ? "RECEIVE OOK AGAIN" : "INVALID ENCODED FRAME");
        return;
    }
    if (exportRaw) {
        const char* error = core::exportFrame(m_e, frameFrequency(), pulses, count);
        setStatus(error ? error : "EXPORTED TO /acme/sub");
        return;
    }
    const auto result = core::transmitOokPulses(frameFrequency(), pulses, count);
    setStatus(result.status);
    M5Cardputer.Speaker.tone(result.ok ? 2400 : 800, 90);
}

void DecodeDetailScreen::storeFrame() {
    core::RfDecoded report = m_e;
    report.freq = frameFrequency();
    const char* error = core::saveFrame(report);
    setStatus(error ? error : "SAVED TO /acme/saved");
}

void DecodeDetailScreen::enter() {
    m_top = 0;
    m_mode = Mode::Detail;
    m_editMode = false;
    m_txStatus[0] = '\0';
    m_statusUntilMs = 0;
    m_detailCount = 0;
    for (uint8_t i = 0; i < m_e.pairCount; ++i) {
        if (!core::isWeatherWireField(m_e.pairs[i].key)) {
            m_detailRows[m_detailCount++] = i;
        }
    }
    m_weatherCount = 0;
    m_weatherSelected = 0;
    if (core::canEditWeather(m_e)) {
        const char* keys[] = {"temperature_C", "humidity", "battery_ok", "channel", "rain_mm"};
        for (const char* key : keys) {
            for (uint8_t i = 0; i < m_e.pairCount; ++i) {
                core::WeatherField field;
                if (strcmp(m_e.pairs[i].key, key) == 0 && core::weatherField(m_e, i, field)) {
                    m_weatherRows[m_weatherCount++] = i;
                    break;
                }
            }
        }
        const auto burst = core::weatherBurst(m_e);
        m_seriesRepeats = std::clamp<uint8_t>(5, burst.minimum, burst.maximum);
    }
    if (m_e.ookCapture) {
        m_capture.reset(new (std::nothrow) int32_t[core::kOokCaptureMaxPulses]);
        m_captureCount = core::rfCopyOokCapture(
            m_e.ookCapture, m_capture.get(), core::kOokCaptureMaxPulses);
        if (!m_captureCount) {
            setStatus(m_capture ? "RAW EXPIRED - RECEIVE AGAIN" : "NOT ENOUGH MEMORY");
            m_capture.reset();
        }
    }
    render();
}

void DecodeDetailScreen::exit() {
    if (m_mode == Mode::SeriesRunning) endSeries("SERIES STOPPED");
}

void DecodeDetailScreen::startSeries() {
    m_seriesPulseCount = core::buildWeatherPulses(
        m_e, g_pulseBuf, kMaxPulses, m_seriesRepeats);
    if (!m_seriesPulseCount) {
        setStatus("INVALID ENCODED FRAME");
        m_mode = Mode::Detail;
        return;
    }
    m_seriesResumeRx = core::rfActive();
    if (!core::rfStop()) {
        setStatus("COULD NOT STOP RX");
        m_mode = Mode::Detail;
        return;
    }
    const uint32_t now = millis();
    m_seriesEnd = now + kSeriesSeconds[m_durationIndex] * 1000UL;
    m_nextBurst = now;
    m_seriesBursts = 0;
    m_mode = Mode::SeriesRunning;
}

bool DecodeDetailScreen::cancelSeriesBurst(void* context) {
    const auto& screen = *static_cast<DecodeDetailScreen*>(context);
    input::update();
    return stopPressed() || reached(millis(), screen.m_seriesEnd);
}

void DecodeDetailScreen::endSeries(const char* status) {
    m_mode = Mode::Detail;
    if (m_seriesResumeRx && !core::rfStart()) {
        Serial.printf("[series] %s; RX resume failed\n", status);
        setStatus("SERIES ENDED - RX RESUME FAILED");
        return;
    }
    if (!status[0]) {
        char summary[48];
        snprintf(summary, sizeof(summary), "SERIES DONE - %u BURSTS",
                 static_cast<unsigned>(m_seriesBursts));
        setStatus(summary);
        return;
    }
    setStatus(status);
}

void DecodeDetailScreen::updateSeries() {
    core::powerKeepAwake();
    const uint32_t now = millis();
    if (stopPressed()) {
        endSeries("SERIES STOPPED");
    } else if (reached(now, m_seriesEnd)) {
        endSeries("");
    } else if (reached(now, m_nextBurst)) {
        const auto result = core::transmitOokPulses(
            frameFrequency(), g_pulseBuf, m_seriesPulseCount, false, cancelSeriesBurst, this);
        if (result.cancelled) {
            endSeries(reached(millis(), m_seriesEnd) ? "" : "SERIES STOPPED");
        } else if (!result.ok) {
            endSeries(result.status);
        } else {
            ++m_seriesBursts;
            m_nextBurst = millis() + kBurstGapMs;
        }
    }
    if (m_mode != Mode::SeriesRunning || millis() - m_lastRender >= 120) render();
}

void DecodeDetailScreen::updateOptions() {
    for (auto ev = input::next(); ev.key != input::Key::kNone || ev.ascii; ev = input::next()) {
        if (!ev.press) continue;
        if (ev.key == input::Key::kEsc || ev.key == input::Key::kBack) {
            m_mode = Mode::Detail;
        } else if (m_mode == Mode::SeriesSetup) {
            if (ev.key == input::Key::kEnter) {
                startSeries();
            } else if (ev.key == input::Key::kUp || ev.key == input::Key::kDown) {
                m_selectRepeats = !m_selectRepeats;
            } else if (ev.key == input::Key::kLeft || ev.key == input::Key::kRight) {
                const int step = ev.key == input::Key::kRight ? 1 : -1;
                if (m_selectRepeats) {
                    const auto burst = core::weatherBurst(m_e);
                    const int count = burst.maximum - burst.minimum + 1;
                    m_seriesRepeats = burst.minimum +
                        (m_seriesRepeats - burst.minimum + step + count) % count;
                } else {
                    m_durationIndex = (m_durationIndex + step + kSeriesDurationCount) %
                                      kSeriesDurationCount;
                }
            }
        } else if (ev.key == input::Key::kEnter) {
            const bool exporting = m_mode == Mode::ChooseExport;
            m_mode = Mode::Detail;
            useFrame(exporting, m_chooseCaptured);
        } else if (ev.key == input::Key::kUp || ev.key == input::Key::kDown ||
                   ev.key == input::Key::kLeft || ev.key == input::Key::kRight) {
            m_chooseCaptured = !m_chooseCaptured;
        }
        render();
        if (m_mode == Mode::Detail || m_mode == Mode::SeriesRunning) return;
    }
}

void DecodeDetailScreen::update() {
    if (m_mode == Mode::SeriesRunning) {
        updateSeries();
        return;
    }
    core::rfLoop();
    if (m_mode == Mode::WeatherEdit) {
        updateWeatherEditor();
        return;
    }
    if (m_mode != Mode::Detail) {
        updateOptions();
        return;
    }

    if (m_statusUntilMs != 0 && static_cast<int32_t>(millis() - m_statusUntilMs) >= 0) {
        m_statusUntilMs = 0;
        m_txStatus[0] = '\0';
    }

    bool dirty = false;
    for (auto ev = input::next(); ev.press || ev.key != input::Key::kNone || ev.ascii != 0;
         ev = input::next()) {
        if (!ev.press) continue;

        if (ev.key == input::Key::kBack || ev.key == input::Key::kEsc) {
            requestExit();
            return;
        }

        if (ev.key == input::Key::kUp) {
            if (m_top > 0) {
                m_top--;
                dirty = true;
            }
            continue;
        }

        if (ev.key == input::Key::kDown) {
            if (m_top + kVisibleRows < m_detailCount) {
                m_top++;
                dirty = true;
            }
            continue;
        }

        if (ev.ascii == 's' || ev.ascii == 'S') {
            storeFrame();
            dirty = true;
            continue;
        }

        const bool canEdit = !isReceiveOnly();
        const bool exporting = ev.ascii == 'x' || ev.ascii == 'X';
        const bool sending = ev.ascii == 't' || ev.ascii == 'T';
        if (exporting || sending) {
            if (canEdit && m_captureCount) {
                m_chooseCaptured = !m_hasEdits;
                m_mode = exporting ? Mode::ChooseExport : Mode::ChooseSend;
                render();
                return;
            }
            if (canEdit || m_captureCount) {
                useFrame(exporting, m_captureCount != 0);
            } else {
                setStatus(m_e.ookCapture ? "RAW EXPIRED - RECEIVE AGAIN" : "NO PLAYABLE OOK CAPTURE");
            }
            dirty = true;
            continue;
        }

        if (!canEdit) continue;

        if (ev.ascii == 'r' || ev.ascii == 'R') {
            m_selectRepeats = false;
            m_mode = Mode::SeriesSetup;
            render();
            return;
        }

        if (ev.ascii == 'e' || ev.ascii == 'E') {
            m_mode = Mode::WeatherEdit;
            m_txStatus[0] = '\0';
            render();
            return;
        }

        if (ev.key == input::Key::kLeft || ev.key == input::Key::kRight ||
            ev.ascii == '-' || ev.ascii == '+' || ev.ascii == '=') {
            const uint8_t index = m_weatherRows[0];
            const float temperature = strtof(m_e.pairs[index].val, nullptr);
            const int step = ev.key == input::Key::kLeft || ev.ascii == '-' ? -1 : 1;
            if (core::setWeatherField(m_e, index, temperature + step)) m_hasEdits = true;
            dirty = true;
        }
    }

    if (dirty || millis() - m_lastRender >= 120) {
        render();
    }
}

void DecodeDetailScreen::updateWeatherEditor() {
    for (auto ev = input::next(); ev.key != input::Key::kNone || ev.ascii; ev = input::next()) {
        if (!ev.press) continue;

        const uint8_t index = m_weatherRows[m_weatherSelected];
        const auto& pair = m_e.pairs[index];
        core::WeatherField field;
        if (!core::weatherField(m_e, index, field)) continue;
        const bool battery = strcmp(pair.key, "battery_ok") == 0;
        const bool enter = ev.key == input::Key::kEnter;
        const bool back = ev.key == input::Key::kBack || ev.ascii == '\b' || ev.ascii == 127;
        const bool escape = ev.key == input::Key::kEsc;
        const char ch = ev.ascii == ',' ? '.' : ev.ascii;
        const bool numeric = (ch >= '0' && ch <= '9') || ch == '-' || ch == '.';
        if (m_editMode) {
            if (escape || (back && !m_inputLen)) {
                m_editMode = false;
                m_txStatus[0] = '\0';
            } else if (back) {
                m_inputBuf[--m_inputLen] = '\0';
            } else if (enter) {
                char* end = nullptr;
                const float value = strtof(m_inputBuf, &end);
                if (end != m_inputBuf && !*end && core::setWeatherField(m_e, index, value)) {
                    m_editMode = false;
                    m_hasEdits = true;
                    m_txStatus[0] = '\0';
                } else {
                    setStatus("INVALID VALUE FOR THIS SENSOR");
                }
            } else if (numeric && m_inputLen + 1 < sizeof(m_inputBuf)) {
                m_inputBuf[m_inputLen++] = ch;
                m_inputBuf[m_inputLen] = '\0';
                m_txStatus[0] = '\0';
            }
        } else if (escape || back || ev.ascii == 'e' || ev.ascii == 'E') {
            m_mode = Mode::Detail;
            render();
            return;
        } else if (ev.key == input::Key::kUp || ev.key == input::Key::kDown) {
            const int step = ev.key == input::Key::kDown ? 1 : -1;
            m_weatherSelected = (m_weatherSelected + step + m_weatherCount) % m_weatherCount;
        } else if (enter && !battery) {
            m_editMode = true;
            m_inputLen = 0;
            m_inputBuf[0] = '\0';
        } else if (enter || ev.key == input::Key::kLeft || ev.key == input::Key::kRight) {
            const float value = strtof(pair.val, nullptr);
            const int direction = ev.key == input::Key::kLeft ? -1 : 1;
            float next = battery ? 1 - value : value + direction;
            if (strcmp(pair.key, "rain_mm") == 0) next = value + direction * 0.3f;
            while (next >= field.minimum && next <= field.maximum &&
                   !core::setWeatherField(m_e, index, next)) {
                next += direction;
            }
            if (next >= field.minimum && next <= field.maximum) m_hasEdits = true;
        }
        render();
    }
}

void DecodeDetailScreen::render() {
    m_lastRender = millis();
    auto& s = draw::appSprite();
    s.fillScreen(kBg);

    if (m_mode == Mode::WeatherEdit) {
        draw::header(s, "EDIT WEATHER");
        s.setFont(kFontSmall);
        draw::textFit(s, kMarginX, 37, kScreenW - 2 * kMarginX, m_e.model, kDim);
        for (uint8_t row = 0; row < m_weatherCount; ++row) {
            const uint8_t index = m_weatherRows[row];
            const auto& pair = m_e.pairs[index];
            core::WeatherField field;
            if (!core::weatherField(m_e, index, field)) continue;
            const bool selected = row == m_weatherSelected;
            const int y = 53 + row * 12;
            const uint16_t color = selected ? kAccent : kFg;
            char label[24];
            snprintf(label, sizeof(label), "%s%s", selected ? "> " : "  ", field.label);
            draw::textFit(s, kMarginX, y, 115, label, color);
            char value[38];
            if (selected && m_editMode) {
                snprintf(value, sizeof(value), "%s_", m_inputBuf);
            } else if (strcmp(pair.key, "battery_ok") == 0) {
                snprintf(value, sizeof(value), "%s", strcmp(pair.val, "1") == 0 ? "OK" : "LOW");
            } else {
                snprintf(value, sizeof(value), "%s %s", pair.val, field.unit);
            }
            draw::textFitR(s, kScreenW - kMarginX, y, 115, value, color);
        }
        draw::hint(s, m_txStatus[0] ? m_txStatus :
                   m_editMode ? "ENTER OK  DEL ERASE  ESC CANCEL" :
                                "UP/DOWN FIELD  LEFT/RIGHT  ENTER");
        s.pushSprite(0, 0);
        return;
    }

    if (m_mode != Mode::Detail) {
        s.setFont(kFontBody);
        char line[52];
        if (m_mode == Mode::SeriesSetup || m_mode == Mode::SeriesRunning) {
            draw::header(s, "WEATHER SERIES");
            snprintf(line, sizeof(line), "%s", m_e.model);
            draw::textFit(s, kMarginX, 41, kScreenW - 2 * kMarginX, line, kFg);
            if (m_mode == Mode::SeriesSetup) {
                snprintf(line, sizeof(line), "%s Duration  %u s", m_selectRepeats ? " " : ">",
                         static_cast<unsigned>(kSeriesSeconds[m_durationIndex]));
                draw::textFit(s, kMarginX, 65, kScreenW - 2 * kMarginX, line,
                              m_selectRepeats ? kFg : kAccent);
                snprintf(line, sizeof(line), "%s Frames per burst  %u", m_selectRepeats ? ">" : " ",
                         static_cast<unsigned>(m_seriesRepeats));
                draw::textFit(s, kMarginX, 87, kScreenW - 2 * kMarginX, line,
                              m_selectRepeats ? kAccent : kFg);
                draw::hint(s, "UP/DOWN FIELD  LEFT/RIGHT  ENTER");
            } else {
                const uint32_t now = millis();
                const uint32_t left = reached(now, m_seriesEnd) ? 0 : (m_seriesEnd - now + 999) / 1000;
                snprintf(line, sizeof(line), "%lu s left   %u bursts",
                         static_cast<unsigned long>(left), static_cast<unsigned>(m_seriesBursts));
                draw::textFit(s, kMarginX, 73, kScreenW - 2 * kMarginX, line, kAccent);
                draw::hint(s, "DEL STOP");
            }
        } else {
            draw::header(s, m_mode == Mode::ChooseExport ? "EXPORT SUB" : "SEND FRAME");
            draw::textFit(s, kMarginX, 55, kScreenW - 2 * kMarginX,
                          m_chooseCaptured ? "> Received RAW" : "  Received RAW",
                          m_chooseCaptured ? kAccent : kFg);
            snprintf(line, sizeof(line), "%s Encode current fields", m_chooseCaptured ? " " : ">");
            draw::textFit(s, kMarginX, 83, kScreenW - 2 * kMarginX, line,
                          m_chooseCaptured ? kFg : kAccent);
            draw::hint(s, "UP/DOWN  ENTER SELECT  ESC");
        }
        s.pushSprite(0, 0);
        return;
    }

    draw::header(s, "DECODE");

    char rssiBuf[16];
    snprintf(rssiBuf, sizeof(rssiBuf), "%d dB", m_e.rssi);
    draw::chip(s, rssiBuf, kScreenW - kMarginX, kTitleY);

    // Model + freq/mod line
    s.setFont(kFontBody);
    draw::textFit(s, kMarginX, 34, kScreenW - 2 * kMarginX, m_e.model, kFg);

    char sub[40];
    snprintf(sub, sizeof(sub), "%.2f MHZ - %s", m_e.freq, m_e.mod[0] ? m_e.mod : "OOK");
    s.setFont(kFontSmall);
    draw::textFit(s, kMarginX, 46, kScreenW - 2 * kMarginX, sub, kDim);

    // Captured payload pairs (scrollable)
    int32_t y = 60;
    for (uint8_t i = 0; i < kVisibleRows; i++) {
        if (m_top + i >= m_detailCount) break;
        const uint8_t idx = m_detailRows[m_top + i];
        s.setFont(kFontSmall);
        draw::textFit(s, kMarginX, y, 108, m_e.pairs[idx].key, kGrey);
        draw::textFitR(s, kScreenW - kMarginX - 8, y, 108, m_e.pairs[idx].val, kFg);
        y += 12;
    }
    draw::scrollbar(s, kScreenW - kMarginX - 2, 54, 36, m_detailCount, kVisibleRows, m_top);

    if (isReceiveOnly()) {
        if (m_txStatus[0]) {
            draw::textFit(s, kMarginX, 105, kScreenW - 2 * kMarginX, m_txStatus, kAccent);
        }
        draw::hint(s, m_captureCount ? "T SEND RAW  X EXPORT  S SAVE" : "S SAVE  UP/DOWN  BACK");
        s.pushSprite(0, 0);
        return;
    }

    s.fillRoundRect(kMarginX, 95, kScreenW - 2 * kMarginX, 20, kRadius, kCard);
    s.setFont(kFontSmall);
    draw::textFit(s, kMarginX + 6, 105, kScreenW - 2 * kMarginX - 12,
                  m_txStatus[0] ? m_txStatus : m_hasEdits ? "FIELDS EDITED  (E EDIT)" : "E EDIT WEATHER FIELDS",
                  m_txStatus[0] || m_hasEdits ? kAccent : kFg);

    draw::hint(s, "T SEND  S SAVE  X EXPORT  R SERIES");
    s.pushSprite(0, 0);
}

}  // namespace acme433::ui
