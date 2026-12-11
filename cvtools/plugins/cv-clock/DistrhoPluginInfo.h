// SPDX-License-Identifier: GPL-3.0-only
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND    "Maquina"
#define DISTRHO_PLUGIN_NAME     "Maquina CV Clock"
#define DISTRHO_PLUGIN_LABEL    "MaquinaCvClock"
#define DISTRHO_PLUGIN_URI      "urn:maquina:cv:clock"
#define DISTRHO_PLUGIN_CLAP_ID  "org.maquina.cv.clock"
#define DISTRHO_PLUGIN_BRAND_ID Mqna
#define DISTRHO_PLUGIN_UNIQUE_ID McCl

#ifndef MAQUINA_NO_UI
#define DISTRHO_PLUGIN_HAS_UI          1
#define DISTRHO_UI_USE_NANOVG          1
#define DISTRHO_UI_USER_RESIZABLE      1
#define DISTRHO_UI_DEFAULT_WIDTH       1100
#define DISTRHO_UI_DEFAULT_HEIGHT      420
#else
#define DISTRHO_PLUGIN_HAS_UI          0
#endif
#define DISTRHO_PLUGIN_IS_RT_SAFE      1
#define DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS 1  // pages: tools/pages.py CV_PAGES (patches/dpf/0002)
// An instrument (MIDI in, unused for now; silent stereo out), so it
// gets its own track / chain in Zynthian and DAWs.
#define DISTRHO_PLUGIN_IS_SYNTH        1
#define DISTRHO_PLUGIN_NUM_INPUTS      0
#define DISTRHO_PLUGIN_NUM_OUTPUTS     2
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT 1
// Always producing output (control signals): hosts must never suspend it as
// silent when no notes arrive (Bitwig did; patches/dpf/0006-infinite-tail.patch).
#define DISTRHO_PLUGIN_INFINITE_TAIL   1
// Host transport (tempo, bar/beat position, play state).
#define DISTRHO_PLUGIN_WANT_TIMEPOS    1

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:InstrumentPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Instrument|Stereo"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "instrument", "utility", "stereo"

#endif
