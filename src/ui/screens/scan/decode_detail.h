/*
- ACME-433 - Decoded frame details and weather sensor editor.
- SPDX-License-Identifier: MIT
 */

#pragma once

#include <cstdint>
#include <memory>

#include "core/rf.h"
#include "ui/screen.h"

namespace acme433::ui {

class DecodeDetailScreen final : public Screen {
public:
    explicit DecodeDetailScreen(const core::RfDecoded& e) : m_e(e) {}

    void enter() override;
    void update() override;
    void exit() override;

private:
    enum class Mode { Detail, WeatherEdit, ChooseSend, ChooseExport, SeriesSetup, SeriesRunning };

    void            render();
    bool            isReceiveOnly() const;
    void            updateWeatherEditor();
    float           frameFrequency() const;
    void            useFrame(bool exportRaw, bool captured);
    void            storeFrame();
    void            setStatus(const char* msg);
    void            updateOptions();
    void            startSeries();
    void            updateSeries();
    void            endSeries(const char* status);
    static bool     cancelSeriesBurst(void* context);

    core::RfDecoded m_e;
    std::unique_ptr<int32_t[]> m_capture;
    size_t          m_captureCount = 0;
    uint32_t        m_lastRender = 0;
    uint8_t         m_top = 0;
    Mode            m_mode = Mode::Detail;
    bool            m_chooseCaptured = true;
    bool            m_selectRepeats = false;
    uint8_t         m_durationIndex = 0;
    uint8_t         m_seriesRepeats = 0;
    bool            m_seriesResumeRx = false;
    uint16_t        m_seriesBursts = 0;
    uint32_t        m_seriesEnd = 0;
    uint32_t        m_nextBurst = 0;
    size_t          m_seriesPulseCount = 0;

    uint8_t         m_weatherRows[5]{};
    uint8_t         m_weatherCount = 0;
    uint8_t         m_weatherSelected = 0;
    uint8_t         m_detailRows[12]{};
    uint8_t         m_detailCount = 0;
    bool            m_hasEdits = false;
    bool            m_editMode = false;
    char            m_inputBuf[12] = {0};
    uint8_t         m_inputLen = 0;
    char            m_txStatus[48] = {0};
    uint32_t        m_statusUntilMs = 0;
};

}  // namespace acme433::ui
