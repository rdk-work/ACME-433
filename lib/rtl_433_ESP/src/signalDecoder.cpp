/*
  rtl_433_ESP - 433.92 MHz protocols library for ESP32

  This library is free software; you can redistribute it and/or
  modify it under the terms of the GNU Lesser General Public
  License as published by the Free Software Foundation; either
  version 3 of the License, or (at your option) any later version.
  This library is distributed in the hope that it will be useful,
  but WITHOUT ANY WARRANTY; without even the implied warranty of
  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
  Lesser General Public License for more details.

  You should have received a copy of the GNU General Public License
  along with library. If not, see <http://www.gnu.org/licenses/>


  Project Structure

  rtl_433_ESP - Main Class
  decoder.cpp - Wrapper and interface for the rtl_433 classes
  receiver.cpp - Wrapper and interface for RadioLib
  rtl_433 - subset of rtl_433 package

*/

#include "signalDecoder.h"

/*----------------------------- rtl_433_ESP Internals -----------------------------*/

#ifndef rtl_433_Decoder_Stack
#  if defined(RTL_ANALYZER) || defined(RTL_ANALYZE)
#    define rtl_433_Decoder_Stack 60000
#  elif defined(RTL_VERBOSE) || defined(RTL_DEBUG)
#    define rtl_433_Decoder_Stack 30000
#  else
#    if OOK_MODULATION
#      define rtl_433_Decoder_Stack 11500
#    else
#      define rtl_433_Decoder_Stack 20000
#    endif
#  endif
#endif

#define rtl_433_Decoder_Priority 2
#define rtl_433_Decoder_Core     1

/*----------------------------- rtl_433_ESP Internals -----------------------------*/

int rtlVerbose = 0;

r_cfg_t g_cfg; // Global config object

TaskHandle_t rtl_433_DecoderHandle;
static const pulse_data_t* decodedCapture = nullptr;
static list_t fskDecoders{};

const pulse_data_t* currentDecodedCapture() {
  if (xTaskGetCurrentTaskHandle() != rtl_433_DecoderHandle) return nullptr;
  return decodedCapture;
}
static QueueHandle_t rtl_433_Queue;

#define PROTOCOL(device) {&device, #device}

#ifndef MY_DEVICES
static constexpr RtlProtocol kOokProtocols[] = {
    PROTOCOL(abmt),
    PROTOCOL(acurite_rain_896),
    PROTOCOL(acurite_th),
    PROTOCOL(acurite_txr),
    PROTOCOL(acurite_986),
    PROTOCOL(acurite_606),
    PROTOCOL(acurite_00275rm),
    PROTOCOL(acurite_590tx),
    PROTOCOL(acurite_01185m),
    PROTOCOL(akhan_100F14),
    PROTOCOL(alectov1),
    PROTOCOL(ambient_weather),
    PROTOCOL(ambientweather_tx8300),
    PROTOCOL(atech_ws308),
    PROTOCOL(auriol_4ld5661),
    PROTOCOL(auriol_aft77b2),
    PROTOCOL(auriol_afw2a1),
    PROTOCOL(auriol_ahfl),
    PROTOCOL(auriol_hg02832),
    PROTOCOL(baldr_rain),
    PROTOCOL(blyss),
    PROTOCOL(brennenstuhl_rcs_2044),
    PROTOCOL(bresser_3ch),
    PROTOCOL(bresser_st1005h),
    PROTOCOL(bt_rain),
    PROTOCOL(burnhardbbq),
    PROTOCOL(calibeur_RF104),
    PROTOCOL(cardin),
    PROTOCOL(celsia_czc1),
    PROTOCOL(chuango),
    PROTOCOL(cmr113),
    PROTOCOL(companion_wtr001),
    PROTOCOL(cotech_36_7959),
    PROTOCOL(digitech_xc0324),
    PROTOCOL(dish_remote_6_3),
    PROTOCOL(dsc_security),
    PROTOCOL(dsc_security_ws4945),
    PROTOCOL(ecowitt),
    PROTOCOL(eurochron_efth800),
    PROTOCOL(elro_db286a),
    PROTOCOL(elv_em1000),
    PROTOCOL(elv_ws2000),
    PROTOCOL(emos_e6016),
    PROTOCOL(emos_e6016_rain),
    PROTOCOL(enocean_erp1),
    PROTOCOL(ert_idm),
    PROTOCOL(ert_netidm),
    PROTOCOL(ert_scm),
    PROTOCOL(esa_energy),
    PROTOCOL(esperanza_ews),
    PROTOCOL(eurochron),
    PROTOCOL(fineoffset_WH2),
    PROTOCOL(fineoffset_WH0530),
    PROTOCOL(fineoffset_wh1050),
    PROTOCOL(fineoffset_wh1080),
    PROTOCOL(fordremote),
    PROTOCOL(fs20),
    PROTOCOL(ft004b),
    PROTOCOL(funkbus_remote),
    PROTOCOL(gasmate_ba1008),
    PROTOCOL(geevon),
    PROTOCOL(generic_motion),
    PROTOCOL(generic_remote),
    PROTOCOL(generic_temperature_sensor),
    PROTOCOL(govee),
    PROTOCOL(govee_h5054),
    PROTOCOL(gt_tmbbq05),
    PROTOCOL(gt_wt_02),
    PROTOCOL(gt_wt_03),
    PROTOCOL(hcs200),
    PROTOCOL(hideki_ts04),
    PROTOCOL(homelead_hg9901),
    PROTOCOL(honeywell),
    PROTOCOL(honeywell_wdb),
    PROTOCOL(ht680),
    PROTOCOL(ibis_beacon),
    PROTOCOL(infactory),
    PROTOCOL(kw9015b),
    PROTOCOL(interlogix),
    PROTOCOL(intertechno),
    PROTOCOL(jasco),
    PROTOCOL(kedsum),
    PROTOCOL(kerui),
    PROTOCOL(klimalogg),
    PROTOCOL(lacrossetx),
    PROTOCOL(lacrosse_tx141x),
    PROTOCOL(lacrosse_ws7000),
    PROTOCOL(lacrossews),
    PROTOCOL(lightwave_rf),
    PROTOCOL(markisol),
    PROTOCOL(maverick_et73),
    PROTOCOL(maverick_et73x),
    PROTOCOL(mebus433),
    PROTOCOL(megacode),
    PROTOCOL(missil_ml0757),
    PROTOCOL(neptune_r900),
    PROTOCOL(new_template),
    PROTOCOL(newkaku),
    PROTOCOL(nexa),
    PROTOCOL(nexus),
    PROTOCOL(nexus_sauna),
    PROTOCOL(nice_flor_s),
    PROTOCOL(norgo),
    PROTOCOL(oil_standard_ask),
    PROTOCOL(opus_xt300),
    PROTOCOL(oregon_scientific),
    PROTOCOL(oregon_scientific_sl109h),
    PROTOCOL(oregon_scientific_v1),
    PROTOCOL(philips_aj3650),
    PROTOCOL(philips_aj7010),
    PROTOCOL(proflame2),
    PROTOCOL(prologue),
    PROTOCOL(proove),
    PROTOCOL(quhwa),
    PROTOCOL(radiohead_ask),
    PROTOCOL(sensible_living),
    PROTOCOL(rainpoint),
    PROTOCOL(rainpoint_hcs012arf),
    PROTOCOL(regency_fan),
    PROTOCOL(revolt_nc5462),
    PROTOCOL(revolt_zx7717),
    PROTOCOL(rftech),
    PROTOCOL(risco_agility),
    PROTOCOL(rosstech_dcu706),
    PROTOCOL(rubicson),
    PROTOCOL(rubicson_48659),
    PROTOCOL(rubicson_pool_48942),
    PROTOCOL(s3318p),
    PROTOCOL(schou_72543_rain),
    PROTOCOL(schraeder),
    PROTOCOL(schrader_EG53MA4),
    PROTOCOL(schrader_SMD3MA4),
    PROTOCOL(scmplus),
    PROTOCOL(secplus_v1),
    PROTOCOL(silvercrest),
    PROTOCOL(ss_sensor),
    PROTOCOL(skylink_motion),
    PROTOCOL(smoke_gs558),
    PROTOCOL(solight_te44),
    PROTOCOL(somfy_rts),
    PROTOCOL(springfield),
    PROTOCOL(telldus_ft0385r),
    PROTOCOL(tfa_30_3221),
    PROTOCOL(tfa_drop_303233),
    PROTOCOL(tfa_pool_thermometer),
    PROTOCOL(tfa_twin_plus_303049),
    PROTOCOL(thermopro_tp11),
    PROTOCOL(thermopro_tp12),
    PROTOCOL(thermopro_tx2),
    PROTOCOL(thermopro_tx2c),
    PROTOCOL(thermor),
    PROTOCOL(tpms_eezrv),
    PROTOCOL(tpms_gm),
    PROTOCOL(tpms_tyreguard400),
    PROTOCOL(ts_ft002),
    PROTOCOL(ttx201),
    PROTOCOL(vaillant_vrt340f),
    PROTOCOL(vauno_en8822c),
    PROTOCOL(visonic_powercode),
    PROTOCOL(watts_thermostat),
    PROTOCOL(waveman),
    PROTOCOL(wec2103),
    PROTOCOL(wg_pb12v1),
    PROTOCOL(ws2032),
    PROTOCOL(wssensor),
    PROTOCOL(wt1024),
    PROTOCOL(wt450),
    PROTOCOL(X10_RF),
    PROTOCOL(x10_sec),
    PROTOCOL(yale_hsa),
    PROTOCOL(dooya),
};

static constexpr RtlProtocol kFskProtocols[] = {
    PROTOCOL(ambientweather_wh31e),
    PROTOCOL(ant_antplus),
    PROTOCOL(apator_metra_erm30),
    PROTOCOL(arad_ms_meter),
    PROTOCOL(archos_tbh),
    PROTOCOL(arexx_ml),
    PROTOCOL(badger_orion),
    PROTOCOL(bresser_5in1),
    PROTOCOL(bresser_6in1),
    PROTOCOL(bresser_7in1),
    PROTOCOL(bresser_leakage),
    PROTOCOL(bresser_lightning),
    PROTOCOL(cavius),
    PROTOCOL(ced7000),
    PROTOCOL(chamberlain_cwpirc),
    PROTOCOL(current_cost),
    PROTOCOL(danfoss_CFR),
    PROTOCOL(deltadore_x3d),
    PROTOCOL(directv),
    PROTOCOL(ecodhome),
    PROTOCOL(efergy_e2_classic),
    PROTOCOL(efergy_optical),
    PROTOCOL(emax),
    PROTOCOL(emontx),
    PROTOCOL(esic_emt7110),
    PROTOCOL(fineoffset_WH25),
    PROTOCOL(fineoffset_WH51),
    PROTOCOL(tfa_303151),
    PROTOCOL(fineoffset_wh1080_fsk),
    PROTOCOL(fineoffset_wh31l),
    PROTOCOL(fineoffset_wh45),
    PROTOCOL(fineoffset_wh46),
    PROTOCOL(fineoffset_wh55),
    PROTOCOL(fineoffset_wn34),
    PROTOCOL(fineoffset_ws80),
    PROTOCOL(fineoffset_ws90),
    PROTOCOL(flowis),
    PROTOCOL(ge_coloreffects),
    PROTOCOL(geo_minim),
    PROTOCOL(gridstream96),
    PROTOCOL(gridstream192),
    PROTOCOL(gridstream384),
    PROTOCOL(hcs200_fsk),
    PROTOCOL(holman_ws5029pcm),
    PROTOCOL(holman_ws5029pwm),
    PROTOCOL(hondaremote),
    PROTOCOL(honeywell_cm921),
    PROTOCOL(honeywell_wdb_fsk),
    PROTOCOL(ikea_sparsnas),
    PROTOCOL(inkbird_ith20r),
    PROTOCOL(insteon),
    PROTOCOL(lacrosse_breezepro),
    PROTOCOL(lacrosse_r1),
    PROTOCOL(lacrosse_th3),
    PROTOCOL(lacrosse_tx31u),
    PROTOCOL(lacrosse_tx34),
    PROTOCOL(lacrosse_tx29),
    PROTOCOL(lacrosse_tx35),
    PROTOCOL(lacrosse_wr1),
    PROTOCOL(m_bus_mode_c_t),
    PROTOCOL(m_bus_mode_c_t_downlink),
    PROTOCOL(m_bus_mode_s),
    PROTOCOL(m_bus_mode_r),
    PROTOCOL(m_bus_mode_f),
    PROTOCOL(marlec_solar),
    PROTOCOL(maverick_xr30),
    PROTOCOL(maverick_xr50),
    PROTOCOL(mueller_hotrod),
    PROTOCOL(oil_smart),
    PROTOCOL(oil_standard),
    PROTOCOL(oil_watchman),
    PROTOCOL(oil_watchman_advanced),
    PROTOCOL(quinetic),
    PROTOCOL(rojaflex),
    PROTOCOL(sharp_spc775),
    PROTOCOL(simplisafe_gen3),
    PROTOCOL(somfy_iohc),
    PROTOCOL(srsmith_pool_srs_2c_tx),
    PROTOCOL(steelmate),
    PROTOCOL(tfa_14_1504_v2),
    PROTOCOL(tfa_303196),
    PROTOCOL(tfa_marbella),
    PROTOCOL(thermopro_tp28b),
    PROTOCOL(thermopro_tp828b),
    PROTOCOL(thermopro_tp829b),
    PROTOCOL(thermopro_tx7b),
    PROTOCOL(tpms_abarth124),
    PROTOCOL(tpms_ave),
    PROTOCOL(tpms_bmw),
    PROTOCOL(tpms_bmwg3),
    PROTOCOL(tpms_citroen),
    PROTOCOL(tpms_elantra2012),
    PROTOCOL(tpms_ford),
    PROTOCOL(tpms_hyundai_vdo),
    PROTOCOL(tpms_jansite),
    PROTOCOL(tpms_jansite_solar),
    PROTOCOL(tpms_kia),
    PROTOCOL(tpms_nissan),
    PROTOCOL(tpms_pmv107j),
    PROTOCOL(tpms_porsche),
    PROTOCOL(tpms_renault),
    PROTOCOL(tpms_renault_0435r),
    PROTOCOL(tpms_toyota),
    PROTOCOL(tpms_truck),
    PROTOCOL(vevor_7in1),
};

static_assert(sizeof(kOokProtocols) / sizeof(*kOokProtocols) == NUMOF_OOK_DEVICES);
static_assert(sizeof(kFskProtocols) / sizeof(*kFskProtocols) == NUMOF_FSK_DEVICES);
#else
static constexpr RtlProtocol kOokProtocols[] = {PROTOCOL(lacrosse_tx141x)};
#endif

#undef PROTOCOL

const RtlProtocol* rtlProtocolTable(bool ook, size_t& count) {
  if (ook) {
    count = sizeof(kOokProtocols) / sizeof(*kOokProtocols);
    return kOokProtocols;
  }
#ifndef MY_DEVICES
  count = sizeof(kFskProtocols) / sizeof(*kFskProtocols);
  return kFskProtocols;
#else
  count = 0;
  return nullptr;
#endif
}

static void registerMode(r_cfg_t* cfg, list_t* decoders, bool ook) {
  size_t count = 0;
  const RtlProtocol* protocols = rtlProtocolTable(ook, count);
  if (!count) return;

  list_ensure_size(decoders, count + 1);
  for (size_t i = 0; i < count; ++i) {
    r_device device = *protocols[i].device;
    if (device.disabled > 0) continue;
    device.protocol_num = i;
    char* arg = nullptr;
#ifdef RTL_VERBOSE
    char verbose[] = "vvv";
    if (static_cast<int>(i) == RTL_VERBOSE) arg = verbose;
#endif
    // Registration retains a copy. The protocol templates remain in flash.
    register_protocol_in_list(cfg, decoders, &device, arg);
  }
}

void rtlSetup() {
  r_cfg_t* cfg = &g_cfg;
  if (!cfg->demod) {
    r_init_cfg(cfg);
    add_log_output(cfg, NULL);
    cfg->conversion_mode = CONVERT_SI;
#ifdef RTL_DEBUG
    cfg->verbosity = RTL_DEBUG + 5;
#else
    cfg->verbosity = rtlVerbose;
#endif

    registerMode(cfg, &cfg->demod->r_devs, true);
    registerMode(cfg, &fskDecoders, false);
#ifdef RTL_FLEX
    // Optional flex decoders require a larger decoder task stack.
    char spec[] = RTL_FLEX;
    r_device* flex = flex_create_device(spec);
    if (flex) {
      list_t* decoders = flex->modulation >= FSK_DEMOD_MIN_VAL ? &fskDecoders : &cfg->demod->r_devs;
      register_protocol_in_list(cfg, decoders, flex, NULL);
      free(flex);
    }
#endif

#ifdef MEMORY_DEBUG
    logprintfLn(LOG_DEBUG, "Pre xQueueCreate heap %d", ESP.getFreeHeap());
#endif
    rtl_433_Queue = xQueueCreate(5, sizeof(pulse_data_t*));

#ifdef MEMORY_DEBUG
    logprintfLn(LOG_DEBUG, "Pre xTaskCreatePinnedToCore heap %d",
                ESP.getFreeHeap());
#endif
#ifdef RESOURCE_DEBUG
    logprintfLn(LOG_INFO, "rtl_433_Decoder_Stack %d", rtl_433_Decoder_Stack);
#endif

    xTaskCreatePinnedToCore(
        rtl_433_DecoderTask, /* Function to implement the task */
        "rtl_433_DecoderTask", /* Name of the task */
        rtl_433_Decoder_Stack, /* Stack size in bytes */
        NULL, /* Task input parameter */
        rtl_433_Decoder_Priority, /* Priority of the task (set lower than core task) */
        &rtl_433_DecoderHandle, /* Task handle. */
        rtl_433_Decoder_Core); /* Core where the task should run */
  }
}

void _setCallback(rtl_433_ESPCallBack callback, char* messageBuffer,
                  int bufferSize) {
  // logprintfLn(LOG_DEBUG, "_setCallback location: %p", callback);

  r_cfg_t* cfg = &g_cfg;
  cfg->callback = callback;
  cfg->messageBuffer = messageBuffer;
  cfg->bufferSize = bufferSize;
}

void _setDebug(int debug) {
  rtlVerbose = debug;
  logprintfLn(LOG_INFO, "Setting rtl_433 debug to: %d", rtlVerbose);
}

// ---------------------------------------------------------------------------------------------------------

void rtl_433_DecoderTask(void* pvParameters) {
  pulse_data_t* rtl_pulses = nullptr;
  for (;;) {
    // logprintfLn(LOG_DEBUG, "rtl_433_DecoderTask awaiting signal");
    xQueueReceive(rtl_433_Queue, &rtl_pulses, portMAX_DELAY);
    // logprintfLn(LOG_DEBUG, "rtl_433_DecoderTask signal received");
#ifdef MEMORY_DEBUG
    uint32_t signalProcessingStart = micros();
#endif

#ifdef RAW_SIGNAL_DEBUG
    logprintf(LOG_INFO, "RAW (%lu): ", rtl_pulses->signalDuration);
    for (int i = 0; i < rtl_pulses->num_pulses; i++) {
      alogprintf(LOG_INFO, "+%d", rtl_pulses->pulse[i]);
      alogprintf(LOG_INFO, "-%d", rtl_pulses->gap[i]);
#  ifdef SIGNAL_RSSI
      alogprintf(LOG_INFO, "(%d)", rtl_pulses->rssi[i]);
#  endif
    }
    alogprintfLn(LOG_INFO, " ");
#endif
#ifdef MEMORY_DEBUG
    logprintfLn(LOG_INFO, "Pre run_%s_demods: %d", rtl_433_ESP::ookModulation ? "OOK" : "FSK", ESP.getFreeHeap());
#endif
    rtl_pulses->sample_rate = 1.0e6;
    r_cfg_t* cfg = &g_cfg;
    cfg->demod->pulse_data = *rtl_pulses;
    int events = 0;

    extern int _esp_fsk_mode;  // r_api.c: modulation tag in decode JSON
    _esp_fsk_mode = !rtl_pulses->capture_ook;

    decodedCapture = rtl_pulses;
    if (rtl_pulses->capture_ook) {
      events = run_ook_demods(&cfg->demod->r_devs, rtl_pulses);
    } else {
      events = run_fsk_demods(&fskDecoders, rtl_pulses);
    }
    decodedCapture = nullptr;
    if (events == 0) {
#ifdef RTL_ANALYZER
      pulse_analyzer(rtl_pulses, rtl_pulses->capture_ook ? 1 : 2);
#endif
      rtl_433_ESP::unparsedSignals++;
#ifdef PUBLISH_UNPARSED
      logprintf(LOG_INFO, "Unparsed Signal length: %lu",
                rtl_pulses->signalDuration);
      alogprintf(LOG_INFO, ", Signal RSSI: %d", rtl_pulses->signalRssi);
      //      alogprintf(LOG_INFO, ", train: %d", _actualPulseTrain);
      //      alogprintf(LOG_INFO, ", messageCount: %d", messageCount);
      alogprintfLn(LOG_INFO, ", pulses: %d", rtl_pulses->num_pulses);

      logprintf(LOG_INFO, "RAW (%lu): ", rtl_pulses->signalDuration);
#  ifndef RAW_SIGNAL_DEBUG
      for (int i = 0; i < rtl_pulses->num_pulses; i++) {
        alogprintf(LOG_INFO, "+%d", rtl_pulses->pulse[i]);
        alogprintf(LOG_INFO, "-%d", rtl_pulses->gap[i]);
#    ifdef SIGNAL_RSSI
        alogprintf(LOG_INFO, "(%d)", rtl_pulses->rssi[i]);
#    endif
      }
      alogprintfLn(LOG_INFO, " ");
#  endif

      // Send a note saying unparsed signal signal received
      data_t* data;
      /* clang-format off */
  data = data_make(
                "model", "",      DATA_STRING,  "undecoded signal",
                "protocol", "",   DATA_STRING,  "signal parsing failed",
                "duration", "",   DATA_INT,     rtl_pulses->signalDuration,
                "rssi", "", DATA_INT,     rtl_pulses->signalRssi,
                "pulses", "",     DATA_INT,     rtl_pulses->num_pulses,
//                "train", "",      DATA_INT,     _actualPulseTrain,
//                "messageCount", "", DATA_INT,   messageCount,
//                "_enabledReceiver", "", DATA_INT, _enabledReceiver,
//                "receiveMode", "", DATA_INT,    receiveMode,
//                "currentRssi", "", DATA_INT,    currentRssi,
//                "rssiThreshold", "", DATA_INT,    rssiThreshold,
                NULL);
      /* clang-format on */

      r_cfg_t* cfg = &g_cfg;
      data_print_jsons(data, cfg->messageBuffer, cfg->bufferSize);
      (cfg->callback)(cfg->messageBuffer);
      data_free(data);

#endif
    }

#ifdef MEMORY_DEBUG
    logprintfLn(LOG_INFO, "Signal processing time: %lu",
                micros() - signalProcessingStart);
    logprintfLn(LOG_INFO, "Post run_ook_demods memory %d", ESP.getFreeHeap());
#endif
#ifdef DEMOD_DEBUG
    logprintfLn(LOG_INFO, "# of messages decoded %d", events);
#endif
    if (events > 0) {
      // alogprintfLn(LOG_INFO, " ");
    }
#if defined(MEMORY_DEBUG)
    else {
      logprintfLn(LOG_DEBUG, "Process rtl_433_DecoderTask stack free: %u",
                  uxTaskGetStackHighWaterMark(rtl_433_DecoderHandle));
      alogprintfLn(LOG_INFO, " ");
    }
#endif
#ifdef MEMORY_DEBUG
    logprintfLn(LOG_INFO, "Pre free rtl_433_DecoderTask: %d",
                ESP.getFreeHeap());
#endif
    free(rtl_pulses);
#ifdef MEMORY_DEBUG
    logprintfLn(LOG_INFO, "Post free rtl_433_DecoderTask: %d",
                ESP.getFreeHeap());
    logprintfLn(LOG_INFO, "rtl_433_DecoderTask uxTaskGetStackHighWaterMark: %d",
                uxTaskGetStackHighWaterMark(NULL));
#endif
  }
}

void processSignal(pulse_data_t* rtl_pulses) {
  // logprintfLn(LOG_DEBUG, "processSignal() about to place signal on
  // rtl_433_Queue");
  if (xQueueSend(rtl_433_Queue, &rtl_pulses, 0) != pdTRUE) {
    logprintfLn(LOG_ERR, "ERROR: rtl_433_Queue full, discarding signal");
    free(rtl_pulses);
  } else {
    // logprintfLn(LOG_DEBUG, "processSignal() signal placed on rtl_433_Queue");
  }
}
