// SPDX-License-Identifier: GPL-3.0-only
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND    "Maquina"
#define DISTRHO_PLUGIN_NAME     "Maquina ASR"
#define DISTRHO_PLUGIN_LABEL    "MaquinaASR"
#define DISTRHO_PLUGIN_URI      "urn:maquina:asr"
#define DISTRHO_PLUGIN_CLAP_ID  "org.maquina.asr"
#define DISTRHO_PLUGIN_BRAND_ID Mqna
#define DISTRHO_PLUGIN_UNIQUE_ID Masr

#ifdef MAQUINA_NO_UI
#define DISTRHO_PLUGIN_HAS_UI              0
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS  0
#else
#define DISTRHO_PLUGIN_HAS_UI              1
#define DISTRHO_PLUGIN_WANT_DIRECT_ACCESS  1
#define DISTRHO_UI_USE_NANOVG              1
#define DISTRHO_UI_USER_RESIZABLE          1
#define DISTRHO_UI_FILE_BROWSER            1
#define DISTRHO_UI_DEFAULT_WIDTH           1040
#define DISTRHO_UI_DEFAULT_HEIGHT          380
#endif

#define DISTRHO_PLUGIN_IS_RT_SAFE          1
#define DISTRHO_PLUGIN_IS_SYNTH            1
#define DISTRHO_PLUGIN_NUM_INPUTS          2
#ifdef MAQUINA_STEREO_OUT
#define DISTRHO_PLUGIN_NUM_OUTPUTS         2
#else
#define DISTRHO_PLUGIN_NUM_OUTPUTS         8
#endif
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT     1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT    1
#define DISTRHO_PLUGIN_WANT_STATE          1
#define DISTRHO_PLUGIN_WANT_FULL_STATE     1
#define DISTRHO_PLUGIN_WANT_LATENCY        0

#define DISTRHO_PLUGIN_LV2_CATEGORY        "lv2:InstrumentPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES     "Instrument|Sampler"
#define DISTRHO_PLUGIN_CLAP_FEATURES       "instrument", "sampler", "synthesizer", "stereo"
#define DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS 1

#endif
