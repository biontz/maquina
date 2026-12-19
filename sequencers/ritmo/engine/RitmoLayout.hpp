// SPDX-License-Identifier: GPL-3.0-only
// RitmoLayout.hpp - Maquina Ritmo's controller pages, the one place that says what is where:
// 14 pages of 8 parameters: Play, Groove, Map & rolls, then one page per track (all of that
// track's musical settings, so the Push banks through the voices), and the setup (notes, MIDI
// channels, clock, capture) at the end. Each page is two Zynthian screens of four (the LV2 port groups,
// in this order), one Push 2 page (zynthpush packs two screens into one page when the second is
// named like the first plus " 2": keep that naming) and one
// CLAP remote-controls page (Bitwig, RitmoPages.hpp). The plugin's parameter order follows
// it; the engine's own order (RitmoParams.hpp) and the symbols stay as they are.
#pragma once

// P(page title, first Zynthian screen, second Zynthian screen, 8 symbols)
#define RITMO_PAGES(P) \
    P("PLAY", "Play", "Play 2", "run", "mode", "length", "division", "swing", "gate", "accent", "velocity") \
    P("GROOVE", "Groove", "Groove 2", "energy", "evolve", "chaos", "chaos_seed", "branch", "variation", "base", "auto_fill") \
    P("MAP / ROLLS", "Map & rolls", "Map & rolls 2", "map_x", "map_y", "fill", "tom_pitches", "roll_hits", "roll_ramp", "roll_place", "roll_build") \
    P("TRACK 1", "T1 Voice", "T1 Voice 2", "t1_density", "t1_synco", "t1_roll", "t1_role", "t1_vshape", "t1_vdepth", "t1_vlength", "t1_humanize") \
    P("TRACK 2", "T2 Voice", "T2 Voice 2", "t2_density", "t2_synco", "t2_roll", "t2_role", "t2_vshape", "t2_vdepth", "t2_vlength", "t2_humanize") \
    P("TRACK 3", "T3 Voice", "T3 Voice 2", "t3_density", "t3_synco", "t3_roll", "t3_role", "t3_vshape", "t3_vdepth", "t3_vlength", "t3_humanize") \
    P("TRACK 4", "T4 Voice", "T4 Voice 2", "t4_density", "t4_synco", "t4_roll", "t4_role", "t4_vshape", "t4_vdepth", "t4_vlength", "t4_humanize") \
    P("TRACK 5", "T5 Voice", "T5 Voice 2", "t5_density", "t5_synco", "t5_roll", "t5_role", "t5_vshape", "t5_vdepth", "t5_vlength", "t5_humanize") \
    P("TRACK 6", "T6 Voice", "T6 Voice 2", "t6_density", "t6_synco", "t6_roll", "t6_role", "t6_vshape", "t6_vdepth", "t6_vlength", "t6_humanize") \
    P("TRACK 7", "T7 Voice", "T7 Voice 2", "t7_density", "t7_synco", "t7_roll", "t7_role", "t7_vshape", "t7_vdepth", "t7_vlength", "t7_humanize") \
    P("TRACK 8", "T8 Voice", "T8 Voice 2", "t8_density", "t8_synco", "t8_roll", "t8_role", "t8_vshape", "t8_vdepth", "t8_vlength", "t8_humanize") \
    P("SETUP NOTE", "Setup note", "Setup note 2", "t1_note", "t2_note", "t3_note", "t4_note", "t5_note", "t6_note", "t7_note", "t8_note") \
    P("SETUP CHANNEL", "Setup channel", "Setup channel 2", "t1_channel", "t2_channel", "t3_channel", "t4_channel", "t5_channel", "t6_channel", "t7_channel", "t8_channel") \
    P("SETUP CLOCK", "Setup clock", "Setup clock 2", "clock_source", "tempo", "tom_mode", "choke", "capture", "capture_to", "capture_bars", "midi_thru")
