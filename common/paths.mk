# paths.mk - where the module families live. Include with MAQUINA_ROOT set to
# the repository root (the top Makefile, common/plugin.mk, tools/render_ref).
#
#   drum02/                 Erica Synths LXR-02 firmware: Kick Tom Snare Cymbal HiHat
#   befaco/plethora/        Befaco Noise Plethora
#   befaco/oneiroi/         Befaco Oneiroi: Oneiroi + Oneiroi FX
#   euro-modules/dredrum/   Dredrum
#   mutable-instruments/    Mutable Instruments: klang/ (Plaits), klong/ (Rings: Klong + Klong FX),
#                           nebel/ (Clouds Superparasites: Oliverb, Looping Delay, Beat-Repeat),
#                           third_party/eurorack (shared, built as libklang.a / libklong.a / libnebel.a)
#   openrb/acida/           OpenRB-338 (ReBirth RB-338 reimplementation): Acida (303) + Acida FX,
#                           the DSP built as libacida.a (openrb/Makefile)
#   s1vave/bl101/           S1Vave (SH-101-style firmware): BL-101 + BL-101 FX,
#                           the DSP built as libbl101.a (s1vave/Makefile)
#   lasynth/la50/           LA synthesis playing D-50 patches (dsynkant + Munt's LA32): LA-50,
#                           the engine built as liblasynth.a (lasynth/Makefile)
#   stringmachine/strings/  a string machine (after jpcima's string-machine) + Plaits' wavetables:
#                           Strings, the engine built as libstrings.a (stringmachine/Makefile)
#   soundscape/aether/      stereo texture/drone synth + spatial/shimmer processor:
#                           Aether + Aether FX, built as libaether.a (soundscape/Makefile)
#   open303/spice/          Open303 diode-ladder TB-303 bass synth (Robin Schmidt):
#                           Spice, built as libspice.a (open303/Makefile)
#   array/array/            Beads-inspired stereo granular / delay / reverb / wavetable processor:
#                           Array, built as libarray.a (array/Makefile)
#   sequencers/ritmo/       Ritmo: MIDI drum pattern generator (after Omnitone Rhythmi +
#                           the Mutable Instruments Grids drum map), header-only engine
#
# each with engine/ (port + host class), third_party/ (vendored sources),
# plugins/<plugin>/ and presets/<voice>/; common/ is shared by all plugins.

DRUM02_DIR   := $(MAQUINA_ROOT)/drum02
PLETHORA_DIR := $(MAQUINA_ROOT)/befaco/plethora
ONEIROI_DIR  := $(MAQUINA_ROOT)/befaco/oneiroi
DREDRUM_DIR  := $(MAQUINA_ROOT)/euro-modules/dredrum
MUTABLE_DIR  := $(MAQUINA_ROOT)/mutable-instruments
KLANG_DIR    := $(MUTABLE_DIR)/klang
KLONG_DIR    := $(MUTABLE_DIR)/klong
NEBEL_DIR    := $(MUTABLE_DIR)/nebel
ACIDA_DIR    := $(MAQUINA_ROOT)/openrb/acida
BL101_DIR    := $(MAQUINA_ROOT)/s1vave/bl101
LA50_DIR     := $(MAQUINA_ROOT)/lasynth/la50
STRINGS_DIR  := $(MAQUINA_ROOT)/stringmachine/strings
AETHER_DIR   := $(MAQUINA_ROOT)/soundscape/aether
SPICE_DIR    := $(MAQUINA_ROOT)/open303/spice
ARRAY_DIR    := $(MAQUINA_ROOT)/array/array
ELEKTRON_DIR := $(MAQUINA_ROOT)/elektron
ENSONIQ_DIR  := $(MAQUINA_ROOT)/ensoniq
RITMO_DIR    := $(MAQUINA_ROOT)/sequencers/ritmo
LXR_FW_INC   := $(DRUM02_DIR)/third_party/lxr-firmware/Core/Inc

# Active Elektron lineup: All-in-One Maquina Drum & Mono + standalone Drum FX & Mono FX
ELEKTRON_PLUGIN_DIRS := $(addprefix elektron/plugins/,drum drum-fx mono mono-fx)
# Ensoniq ASR-10 hardware-level emulator plugin
ENSONIQ_PLUGIN_DIRS := ensoniq/plugins/asr
# Paused single-engine synth plugins (kept in-repo, buildable via `make elektron-single-plugins`)
ELEKTRON_SINGLE_PLUGIN_DIRS := $(addprefix elektron/plugins/,drum-trx drum-efm drum-e12 drum-pi \
	mono-sw mono-sid mono-fm mono-vo mono-digi)

# plugin directories, in build order
PLUGIN_DIRS := $(addprefix drum02/plugins/,kick tom snare cymbal hihat) \
	euro-modules/dredrum/plugins/dredrum befaco/plethora/plugins/plethora \
	befaco/oneiroi/plugins/oneiroi befaco/oneiroi/plugins/oneiroi-fx \
	mutable-instruments/klang/plugins/klang mutable-instruments/klong/plugins/klong \
	mutable-instruments/klong/plugins/klong-fx \
	openrb/acida/plugins/acida openrb/acida/plugins/acida-fx \
	s1vave/bl101/plugins/bl101 s1vave/bl101/plugins/bl101-fx \
	lasynth/la50/plugins/la50 stringmachine/strings/plugins/strings \
	soundscape/aether/plugins/aether soundscape/aether/plugins/aether-fx \
	open303/spice/plugins/spice array/array/plugins/array \
	mutable-instruments/nebel/plugins/nebel \
	$(ENSONIQ_PLUGIN_DIRS) \
	sequencers/ritmo/plugins/ritmo
ifneq ($(CROSS_COMPILING),true)
PLUGIN_DIRS += $(ELEKTRON_PLUGIN_DIRS)
endif

# every plugin and tool: shared code, the host classes, and the LXR firmware
# headers (VoiceTypes.hpp uses its Parameters.h)
MAQUINA_INCLUDES := -I$(MAQUINA_ROOT)/common -I$(DRUM02_DIR)/engine -I$(DRUM02_DIR)/engine/fw_shim \
	-I$(LXR_FW_INC) -I$(DREDRUM_DIR)/engine -I$(PLETHORA_DIR)/engine -I$(ONEIROI_DIR)/engine \
	-I$(KLANG_DIR)/engine -I$(KLONG_DIR)/engine -I$(ACIDA_DIR)/engine -I$(BL101_DIR)/engine \
	-I$(LA50_DIR)/engine -I$(STRINGS_DIR)/engine -I$(AETHER_DIR)/engine -I$(SPICE_DIR)/engine \
	-I$(ARRAY_DIR)/engine -I$(NEBEL_DIR)/engine -I$(ELEKTRON_DIR)/engine

# the vendored Noise Plethora port + its VCV Rack stand-in
PLETHORA_INCLUDES := -I$(PLETHORA_DIR)/engine/compat -I$(PLETHORA_DIR)/third_party/noise-plethora/src

# the vendored Oneiroi engine + OWL library; compat/ first (Patch.h, heap.h stand-ins)
ONEIROI_INCLUDES := -I$(ONEIROI_DIR)/engine/compat -I$(ONEIROI_DIR)/engine \
	-I$(ONEIROI_DIR)/third_party/oneiroi -I$(ONEIROI_DIR)/third_party/owlprogram/LibSource

# the vendored S1Vave firmware headers (the engine port and its reference only)
S1VAVE_INCLUDES := -I$(BL101_DIR)/third_party/s1vave/firmware/src -I$(BL101_DIR)/third_party/s1vave/firmware/gen

# the vendored Mutable Instruments code (Engine.cpp of Klang / Klong defines TEST,
# as the libraries are built: see mutable-instruments/eurorack.mk)
EURORACK_INCLUDES := -I$(MUTABLE_DIR)/third_party/eurorack
OPEN303_INCLUDES  := -I$(SPICE_DIR)/third_party/open303
ELEKTRON_INCLUDES := -DASMJIT_STATIC \
	-I$(ELEKTRON_DIR)/third_party/gearmulator-md-mm/source/elektron/md \
	-I$(ELEKTRON_DIR)/third_party/gearmulator-md-mm/source/framework \
	-I$(ELEKTRON_DIR)/third_party/gearmulator-md-mm/source/cpu \
	-I$(ELEKTRON_DIR)/third_party/gearmulator-md-mm/source/cpu/dsp56300/source \
	-I$(ELEKTRON_DIR)/third_party/gearmulator-md-mm/source/cpu/dsp56300/source/asmjit/src
