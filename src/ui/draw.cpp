/*
 * ACME-433 - shared screen chrome.
 * SPDX-License-Identifier: MIT
 */

#include "ui/draw.h"

#include <M5Cardputer.h>
#include <cmath>

#include "ui/theme.h"

namespace acme433::ui::draw {

void header(lgfx::LGFXBase& d, const char* text) {
    d.fillRect(0, 0, kScreenW, kTitleSep, kHeader);
    d.fillRect(0, 0, 4, kTitleSep, kAccent);
    d.setFont(kFontTitle);
    textFit(d, kMarginX + 3, kTitleY, kScreenW - 2 * kMarginX - 3, text, kFg);
    d.drawFastHLine(0, kTitleSep, kScreenW, kLine);
}

void hint(lgfx::LGFXBase& d, const char* text) {
    d.drawFastHLine(kMarginX, kHintY - 7, kScreenW - 2 * kMarginX, kLine);
    d.setFont(kFontSmall);
    d.setTextColor(kGrey);
    d.setTextDatum(lgfx::textdatum_t::middle_center);
    d.drawString(text, kScreenW / 2, kHintY);
}

void row(lgfx::LGFXBase& d, int32_t y, const char* label, bool selected,
         const char* value, uint32_t frame, uint16_t valueColor) {
    if (selected) {
        d.fillRoundRect(kRowInset, y - kBarHalf + 1, kScreenW - 2 * kRowInset,
                        kBarHalf * 2 - 2, kRadius, kCard);
        d.fillRect(kMarginX, y - kBarHalf + 3, 3, kBarHalf * 2 - 6, kAccent);
    }

    d.setFont(kFontBody);
    const int32_t labelX = kMarginX + 12;
    const int32_t valueX = kScreenW - kMarginX - 2;
    const int32_t labelW = rowLabelW(selected, value != nullptr);
    marquee(d, labelX, y, labelW, label, selected ? kAccent : kGrey,
            selected ? frame : 0);

    if (value) {
        d.setTextDatum(lgfx::textdatum_t::middle_right);
        d.setTextColor(selected ? valueColor : kDim);
        d.drawString(value, valueX, y);
    }
}

void chip(lgfx::LGFXBase& d, const char* text, int32_t right, int32_t y) {
    d.setFont(kFontSmall);
    const int32_t cw = d.textWidth(text) + 16;
    d.fillRoundRect(right - cw, y - 9, cw, 18, kRadius, kCard);
    d.setTextColor(kAccent);
    d.setTextDatum(lgfx::textdatum_t::middle_center);
    d.drawString(text, right - cw / 2, y);
}

void statPair(lgfx::LGFXBase& d, int32_t cx, int32_t y, const char* value,
              const char* label, uint16_t valueColor) {
    d.setFont(kFontBody);
    const int32_t vw = d.textWidth(value);
    const int32_t lw = d.textWidth(label);
    const int32_t left = cx - (vw + 6 + lw) / 2;
    d.setTextColor(valueColor);
    d.setTextDatum(lgfx::textdatum_t::middle_right);
    d.drawString(value, left + vw, y);
    d.setTextColor(kGrey);  // on-card text: dim would be illegible
    d.setTextDatum(lgfx::textdatum_t::middle_left);
    d.drawString(label, left + vw + 6, y);
}

void marquee(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
             const char* text, uint16_t color, uint32_t frame) {
    if (!text) return;
    const int32_t tw = d.textWidth(text);
    d.setTextDatum(lgfx::textdatum_t::middle_left);
    d.setTextColor(color);
    if (tw <= w) {
        d.drawString(text, x, y);
        return;
    }
    const int32_t  travel = tw - w;
    const uint32_t hold = 45;  // frames (~3 s) held at each end
    const uint32_t cycle = 2 * (travel + hold);
    const uint32_t t = frame % cycle;
    int32_t        off;
    if (t < hold)
        off = 0;
    else if (t < hold + travel)
        off = static_cast<int32_t>(t - hold);
    else if (t < 2 * hold + travel)
        off = travel;
    else
        off = static_cast<int32_t>(cycle - t);

    d.setClipRect(x, 0, w, kScreenH);
    d.drawString(text, x - off, y);
    d.clearClipRect();
}

void textFit(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
             const char* text, uint16_t color) {
    if (!text) return;
    d.setTextDatum(lgfx::textdatum_t::middle_left);
    d.setTextColor(color);
    if (d.textWidth(text) <= w) {
        d.drawString(text, x, y);
        return;
    }
    char   buf[49];
    size_t len = strlen(text);
    if (len > sizeof(buf) - 3) len = sizeof(buf) - 3;
    memcpy(buf, text, len);
    while (len > 1) {
        memcpy(buf + len, "..", 3);
        if (d.textWidth(buf) <= w) {
            d.drawString(buf, x, y);
            return;
        }
        len--;
    }
    d.drawString("..", x, y);
}

void textFitR(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t w,
              const char* text, uint16_t color) {
    if (!text) return;
    d.setTextDatum(lgfx::textdatum_t::middle_right);
    d.setTextColor(color);
    if (d.textWidth(text) <= w) {
        d.drawString(text, x, y);
        return;
    }
    char   buf[49];
    size_t len = strlen(text);
    if (len > sizeof(buf) - 3) len = sizeof(buf) - 3;
    for (size_t cut = 1; cut < len; cut++) {
        buf[0] = '.';
        buf[1] = '.';
        memcpy(buf + 2, text + cut, len - cut);
        buf[2 + len - cut] = 0;
        if (d.textWidth(buf) <= w) {
            d.drawString(buf, x, y);
            return;
        }
    }
    d.drawString("..", x, y);
}

void scrollbar(lgfx::LGFXBase& d, int32_t x, int32_t y, int32_t h,
               uint8_t count, uint8_t visible, uint8_t top) {
    if (count <= visible) return;
    d.fillRoundRect(x, y, 3, h, 1, kCard);
    const int32_t travel = h - 4;
    const int32_t thumb = 8 + (travel - 8) * visible / count;  // never a sliver
    const int32_t yy = y + (travel - thumb) * top / (count - visible);
    d.fillRoundRect(x, yy, 3, thumb, 1, kAccent);
}

void rssiBars(lgfx::LGFXBase& d, int32_t right, int32_t baseY, int32_t rssi) {
    static const int32_t kH[4] = {3, 6, 9, 12};
    int                  lit = rssi >= -50   ? 4
                               : rssi >= -65 ? 3
                               : rssi >= -80 ? 2
                               : rssi >= -95 ? 1
                                             : 0;
    for (int i = 0; i < 4; i++) {
        const int32_t x = right - 4 - (3 - i) * 6;
        d.fillRect(x, baseY - kH[i], 4, kH[i], i < lit ? kAccent : kDim);
    }
}

void wave(lgfx::LGFXBase& d, int32_t cx, int32_t cy, uint32_t frame) {
    constexpr int32_t kCols = 21;
    constexpr int32_t kPitch = 6;
    constexpr int32_t kWidth = kCols * kPitch - 2;
    int32_t           x = cx - kWidth / 2;
    for (int32_t i = 0; i < kCols; i++, x += kPitch) {
        float   env = sinf(3.14159f * i / (kCols - 1));
        float   w = 0.5f + 0.5f * sinf(i * 0.55f + frame * 0.35f);
        int32_t h = 2 + static_cast<int32_t>(env * w * 12 + 0.5f);
        h &= ~1;  // quantize to even heights: chunky bitmap feel
        if (h < 2) h = 2;
        d.fillRect(x, cy - h / 2, 4, h, kAccent);
    }
}

lgfx::LGFX_Sprite& appSprite() {
    static lgfx::LGFX_Sprite s(&M5Cardputer.Display);
    if (!s.getBuffer()) {
        s.setColorDepth(16);
        s.createSprite(kScreenW, kScreenH);
    }
    return s;
}

}  // namespace acme433::ui::draw
