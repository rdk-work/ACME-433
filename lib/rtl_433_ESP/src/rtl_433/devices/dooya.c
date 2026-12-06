/* SPDX-License-Identifier: GPL-3.0-or-later */

#include "decoder.h"

static int dooya_decode(r_device *decoder, bitbuffer_t *bitbuffer)
{
    for (unsigned row = 0; row < bitbuffer->num_rows; ++row) {
        if (bitbuffer->bits_per_row[row] != 40 || !bitbuffer->syncs_before_row[row])
            continue;

        uint8_t const *b = bitbuffer->bb[row];
        // The shared PWM slicer codes a short mark as 1. Dooya codes it as 0.
        int id = ((b[0] << 16) | (b[1] << 8) | b[2]) ^ 0xffffff;
        int channel = b[3] ^ 0xff;
        int command = b[4] ^ 0xff;
        data_t *data = data_make(
                "model", "", DATA_STRING, "Dooya",
                "id", "Remote ID", DATA_FORMAT, "%06x", DATA_INT, id,
                "channel", "Channel byte", DATA_INT, channel,
                "button", "Button code", DATA_INT, command >> 4,
                "check", "Check nibble", DATA_INT, command & 0x0f,
                NULL);
        decoder_output_data(decoder, data);
        return 1;
    }
    return DECODE_ABORT_LENGTH;
}

static char const *const output_fields[] = {
        "model", "id", "channel", "button", "check", NULL,
};

// DC1602 capture matches the receive timings documented by ESPHome's DooyaProtocol.
r_device const dooya = {
        .name        = "Dooya 40-bit remote",
        .modulation  = OOK_PULSE_PWM,
        .short_width = 350,
        .long_width  = 750,
        .sync_width  = 5000,
        .tolerance   = 190,
        .gap_limit   = 2400,
        .reset_limit = 15000,
        .decode_fn   = &dooya_decode,
        .fields      = output_fields,
};
