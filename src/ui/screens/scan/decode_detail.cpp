/*
- ACME-433 - DECODE DETAIL: formatted view of one decoded report + TX temperature editor.
- SPDX-License-Identifier: MIT
 */

#include "ui/screens/scan/decode_detail.h"

#include <M5Cardputer.h>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#include "core/power.h"
#include "core/rf.h"
#include "core/saved_frames.h"
#include "core/tx_spoof.h"
#include "input/input.h"
#include "ui/draw.h"
#include "ui/theme.h"

namespace acme433::ui {
namespace {

// AFW 2 A1 uses 12 repetitions of 36 bits plus the separator after each row.
constexpr size_t  kMaxPulses = 12 * (36 * 2 + 2);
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
    return !core::canEditTemperature(m_e);
}

void DecodeDetailScreen::initTempFromReport() {
    bool found = false;
    for (uint8_t i = 0; i < m_e.pairCount; i++) {
        if (strcmp(m_e.pairs[i].key, "temperature_C") == 0) {
            m_editTempC = strtof(m_e.pairs[i].val, nullptr);
            found = true;
            break;
        }
    }
    if (!found) {
        m_editTempC = -12.0f;
    }
    snprintf(m_inputBuf, sizeof(m_inputBuf), "%.1f", m_editTempC);
    m_inputLen = static_cast<uint8_t>(strlen(m_inputBuf));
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
        count = core::buildSpoofedSensorPulses(m_e, m_editTempC, g_pulseBuf, kMaxPulses);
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
    if (!isReceiveOnly()) {
        for (uint8_t i = 0; i < report.pairCount; ++i) {
            auto& field = report.pairs[i];
            if (strcmp(field.key, "temperature_C") == 0) {
                snprintf(field.val, sizeof(field.val), "%.1f", m_editTempC);
                break;
            }
        }
    }
    const char* error = core::saveFrame(report);
    setStatus(error ? error : "SAVED TO /acme/saved");
}

void DecodeDetailScreen::enter() {
    m_top = 0;
    m_mode = Mode::Detail;
    m_editMode = false;
    m_txStatus[0] = '\0';
    m_statusUntilMs = 0;
    if (!isReceiveOnly()) initTempFromReport();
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
    m_seriesPulseCount = core::buildSpoofedSensorPulses(
        m_e, m_editTempC, g_pulseBuf, kMaxPulses, m_seriesRepeats);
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
                    m_seriesRepeats = 4 + (m_seriesRepeats - 4 + step + 3) % 3;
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

        if (m_editMode) {
            if (ev.key == input::Key::kEsc) {
                m_editMode = false;
                snprintf(m_inputBuf, sizeof(m_inputBuf), "%.1f", m_editTempC);
                m_inputLen = static_cast<uint8_t>(strlen(m_inputBuf));
                dirty = true;
                continue;
            }
            if (ev.key == input::Key::kBack || ev.ascii == '\b' || ev.ascii == 127) {
                if (m_inputLen > 0) {
                    m_inputLen--;
                    m_inputBuf[m_inputLen] = '\0';
                    dirty = true;
                }
                continue;
            }
            if (ev.key == input::Key::kEnter || ev.ascii == '\r' || ev.ascii == '\n') {
                char* end = nullptr;
                const float value = strtof(m_inputBuf, &end);
                if (end == m_inputBuf || *end != '\0' || !std::isfinite(value)) {
                    setStatus("INVALID TEMPERATURE");
                    dirty = true;
                    continue;
                }
                m_editTempC = value;
                snprintf(m_inputBuf, sizeof(m_inputBuf), "%.1f", m_editTempC);
                m_inputLen = static_cast<uint8_t>(strlen(m_inputBuf));
                m_editMode = false;
                m_txStatus[0] = '\0';
                dirty = true;
                continue;
            }
            const char ch = ev.ascii == ',' ? '.' : ev.ascii;
            if ((ch >= '0' && ch <= '9') || ch == '-' || ch == '.') {
                if (m_inputLen + 1 < sizeof(m_inputBuf)) {
                    m_inputBuf[m_inputLen++] = ch;
                    m_inputBuf[m_inputLen] = '\0';
                    m_txStatus[0] = '\0';
                    dirty = true;
                }
            }
            continue;
        }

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
            if (m_e.pairCount > kVisibleRows && m_top + kVisibleRows < m_e.pairCount) {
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
                m_chooseCaptured = true;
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

        if (ev.key == input::Key::kLeft || ev.ascii == '-') {
            m_editTempC -= 1.0f;
            snprintf(m_inputBuf, sizeof(m_inputBuf), "%.1f", m_editTempC);
            m_inputLen = static_cast<uint8_t>(strlen(m_inputBuf));
            dirty = true;
            continue;
        }

        if (ev.key == input::Key::kRight || ev.ascii == '+' || ev.ascii == '=') {
            m_editTempC += 1.0f;
            snprintf(m_inputBuf, sizeof(m_inputBuf), "%.1f", m_editTempC);
            m_inputLen = static_cast<uint8_t>(strlen(m_inputBuf));
            dirty = true;
            continue;
        }

        if (ev.ascii == 'e' || ev.ascii == 'E') {
            m_editMode = true;
            m_inputLen = 0;
            m_inputBuf[0] = '\0';
            m_txStatus[0] = '\0';
            dirty = true;
            continue;
        }

    }

    if (dirty || millis() - m_lastRender >= 120) {
        render();
    }
}

void DecodeDetailScreen::render() {
    m_lastRender = millis();
    auto& s = draw::appSprite();
    s.fillScreen(kBg);

    if (m_mode != Mode::Detail) {
        s.setFont(kFontBody);
        char line[52];
        if (m_mode == Mode::SeriesSetup || m_mode == Mode::SeriesRunning) {
            draw::header(s, "WEATHER SERIES");
            snprintf(line, sizeof(line), "%s   %.1f C", m_e.model, m_editTempC);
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
            snprintf(line, sizeof(line), "%s Encoder  %.1f C", m_chooseCaptured ? " " : ">",
                     m_editTempC);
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
        uint8_t idx = m_top + i;
        if (idx >= m_e.pairCount) break;
        s.setFont(kFontSmall);
        draw::textFit(s, kMarginX, y, 108, m_e.pairs[idx].key, kGrey);
        draw::textFitR(s, kScreenW - kMarginX - 8, y, 108, m_e.pairs[idx].val, kFg);
        y += 12;
    }
    draw::scrollbar(s, kScreenW - kMarginX - 2, 54, 36, m_e.pairCount, kVisibleRows, m_top);

    if (isReceiveOnly()) {
        if (m_txStatus[0]) {
            draw::textFit(s, kMarginX, 105, kScreenW - 2 * kMarginX, m_txStatus, kAccent);
        }
        draw::hint(s, m_captureCount ? "T SEND RAW  X EXPORT  S SAVE" : "S SAVE  UP/DOWN  BACK");
        s.pushSprite(0, 0);
        return;
    }

    // TX Temperature bar
    s.fillRoundRect(kMarginX, 95, kScreenW - 2 * kMarginX, 20, kRadius, kCard);
    s.setFont(kFontSmall);
    char txLine[48];
    if (m_txStatus[0]) {
        snprintf(txLine, sizeof(txLine), "%s", m_txStatus);
        draw::textFit(s, kMarginX + 6, 105, kScreenW - 2 * kMarginX - 12, txLine, kAccent);
    } else if (m_editMode) {
        snprintf(txLine, sizeof(txLine), "EDIT TEMP: %s_", m_inputBuf);
        draw::textFit(s, kMarginX + 6, 105, kScreenW - 2 * kMarginX - 12, txLine, kAccent);
    } else {
        snprintf(txLine, sizeof(txLine), "TX TEMP: %.1f C  (E EDIT)", m_editTempC);
        draw::textFit(s, kMarginX + 6, 105, kScreenW - 2 * kMarginX - 12, txLine, kFg);
    }

    draw::hint(s, m_editMode ? "0-9/-/.   ENTER OK   ESC CANCEL"
                             : "T SEND  S SAVE  X EXPORT  R SERIES");
    s.pushSprite(0, 0);
}

}  // namespace acme433::ui
