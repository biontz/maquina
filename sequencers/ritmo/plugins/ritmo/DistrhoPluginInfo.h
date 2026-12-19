// SPDX-License-Identifier: GPL-3.0-only
#ifndef DISTRHO_PLUGIN_INFO_H_INCLUDED
#define DISTRHO_PLUGIN_INFO_H_INCLUDED

#define DISTRHO_PLUGIN_BRAND    "Maquina"
#define DISTRHO_PLUGIN_NAME     "Maquina Ritmo"
#define DISTRHO_PLUGIN_LABEL    "MaquinaRitmo"
#define DISTRHO_PLUGIN_URI      "urn:maquina:ritmo"
#define DISTRHO_PLUGIN_CLAP_ID  "org.maquina.ritmo"
#define DISTRHO_PLUGIN_BRAND_ID Mqna
#define DISTRHO_PLUGIN_UNIQUE_ID Mqrt

// MIDI only: no audio ports, no editor yet (Zynthian pages the parameters itself)
#define DISTRHO_PLUGIN_HAS_UI           0
#define DISTRHO_PLUGIN_IS_RT_SAFE       1
#define DISTRHO_PLUGIN_IS_SYNTH         0
#define DISTRHO_PLUGIN_NUM_INPUTS       0
#define DISTRHO_PLUGIN_NUM_OUTPUTS      0
#define DISTRHO_PLUGIN_WANT_MIDI_INPUT  1
#define DISTRHO_PLUGIN_WANT_MIDI_OUTPUT 1
#define DISTRHO_PLUGIN_WANT_TIMEPOS     1
#define DISTRHO_PLUGIN_WANT_PROGRAMS    1  // Init + factory grooves (RitmoPresets.generated.hpp)

#define DISTRHO_PLUGIN_LV2_CATEGORY    "lv2:MIDIPlugin"
#define DISTRHO_PLUGIN_VST3_CATEGORIES "Fx|Generator"
#define DISTRHO_PLUGIN_CLAP_FEATURES   "note-effect", "drum-machine"
#define DISTRHO_PLUGIN_CLAP_REMOTE_CONTROLS 1  // RitmoPages.hpp (patches/dpf/0002)

#endif
