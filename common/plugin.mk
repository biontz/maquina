# plugin.mk - shared Makefile part for the voice plugins.
# Set NAME and MAQUINA_VOICE_INDEX (and MAQUINA_DREDRUM = 1 for Maquina
# Dredrum, MAQUINA_PLETHORA = 1 for Maquina Plethora, MAQUINA_ONEIROI = 1 for
# Maquina Oneiroi / Oneiroi FX, MAQUINA_KLANG = 1 for Maquina Klang,
# MAQUINA_KLONG = 1 for Maquina Klong / Klong FX, MAQUINA_ACIDA = 1 for Maquina
# Acida / Acida FX, MAQUINA_BL101 = 1 for Maquina BL-101 / BL-101 FX,
# MAQUINA_LA50 = 1 for Maquina LA-50, MAQUINA_STRINGS = 1 for Maquina Strings),
# then include this file.

# the repository root, from where this file is (plugins sit at different depths)
MAQUINA_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)
include $(MAQUINA_ROOT)/common/paths.mk

# MAQUINA_ARCH: empty for a native build, e.g. "aarch64" for a cross build
# (see the top-level Makefile); keeps objects and bundles apart.
ifeq ($(MAQUINA_ARCH),)
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin
else
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine-$(MAQUINA_ARCH)
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(MAQUINA_ARCH)/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin-$(MAQUINA_ARCH)
endif

FILES_DSP = Plugin.cpp
# Maquina Plethora: the Noise Plethora port in its own translation unit
ifeq ($(MAQUINA_PLETHORA),1)
FILES_DSP += Engine.cpp
endif
# Maquina Oneiroi: the Oneiroi engine + OWL library in their own translation unit
ifeq ($(MAQUINA_ONEIROI),1)
FILES_DSP += Engine.cpp
endif
# Maquina Klang / Klong: the host with the Mutable headers in its own
# translation unit; the Mutable code itself is libklang.a / libklong.a
ifneq ($(MAQUINA_KLANG)$(MAQUINA_KLONG)$(MAQUINA_NEBEL)$(MAQUINA_ACIDA)$(MAQUINA_BL101)$(MAQUINA_LA50)$(MAQUINA_STRINGS)$(MAQUINA_AETHER)$(MAQUINA_SPICE)$(MAQUINA_ARRAY)$(MAQUINA_ELEKTRON),)
FILES_DSP += Engine.cpp
endif

# MAQUINA_NO_UI=true: DSP-only build (Raspberry Pi / Machinista)
ifneq ($(MAQUINA_NO_UI),true)
FILES_UI = UI.cpp
UI_TYPE = opengl
endif

include $(MAQUINA_ROOT)/dpf/Makefile.plugins.mk

ifeq ($(MAQUINA_NO_UI),true)
BUILD_CXX_FLAGS += -DMAQUINA_NO_UI
endif
# MAQUINA_DREDRUM=1: the Dredrum engine (DredrumHost) instead of the LXR one
ifeq ($(MAQUINA_DREDRUM),1)
BUILD_CXX_FLAGS += -DMAQUINA_DREDRUM=1
endif
# MAQUINA_PLETHORA=1: the Noise Plethora port (PlethoraHost)
ifeq ($(MAQUINA_PLETHORA),1)
BUILD_CXX_FLAGS += -DMAQUINA_PLETHORA=1 $(PLETHORA_INCLUDES)
endif
# MAQUINA_ONEIROI=1: the Befaco Oneiroi engine (OneiroiHost). The OWL library
# type-puns floats (fastpow.c, Commons.h Power()): no strict aliasing.
ifeq ($(MAQUINA_ONEIROI),1)
BUILD_CXX_FLAGS += -DMAQUINA_ONEIROI=1 -fno-strict-aliasing $(ONEIROI_INCLUDES)
endif
# MAQUINA_KLANG=1 / MAQUINA_KLONG=1: the Mutable Instruments Plaits / Rings ports
ifeq ($(MAQUINA_KLANG),1)
BUILD_CXX_FLAGS += -DMAQUINA_KLANG=1 $(EURORACK_INCLUDES)
LINK_FLAGS += $(ENGINE_BUILD)/libklang.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libklang.a
endif
ifeq ($(MAQUINA_KLONG),1)
BUILD_CXX_FLAGS += -DMAQUINA_KLONG=1 $(EURORACK_INCLUDES)
LINK_FLAGS += $(ENGINE_BUILD)/libklong.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libklong.a
endif
ifeq ($(MAQUINA_NEBEL),1)
BUILD_CXX_FLAGS += -DMAQUINA_NEBEL=1 -Wno-narrowing $(EURORACK_INCLUDES)
LINK_FLAGS += $(ENGINE_BUILD)/libnebel.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libnebel.a
endif
# MAQUINA_ACIDA=1: OpenRB-338's 303 / effects (AcidaHost); the DSP is libacida.a,
# built bit-exact without -ffast-math (openrb/Makefile)
ifeq ($(MAQUINA_ACIDA),1)
BUILD_CXX_FLAGS += -DMAQUINA_ACIDA=1
LINK_FLAGS += $(ENGINE_BUILD)/libacida.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libacida.a
endif
# MAQUINA_BL101=1: S1Vave's synth / effects (Bl101Host); the DSP is libbl101.a,
# built bit-exact (s1vave/Makefile)
ifeq ($(MAQUINA_BL101),1)
BUILD_CXX_FLAGS += -DMAQUINA_BL101=1
LINK_FLAGS += $(ENGINE_BUILD)/libbl101.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libbl101.a
endif
# MAQUINA_LA50=1: Maquina LA-50 (La50Host); the engine is liblasynth.a
ifeq ($(MAQUINA_LA50),1)
BUILD_CXX_FLAGS += -DMAQUINA_LA50=1
LINK_FLAGS += $(ENGINE_BUILD)/liblasynth.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/liblasynth.a
endif
# MAQUINA_STRINGS=1: Maquina Strings (StringsHost); the engine is libstrings.a (stringmachine/Makefile),
# Plaits' wave tables come from libklang.a
ifeq ($(MAQUINA_STRINGS),1)
BUILD_CXX_FLAGS += -DMAQUINA_STRINGS=1
LINK_FLAGS += $(ENGINE_BUILD)/libstrings.a $(ENGINE_BUILD)/libklang.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libstrings.a $(ENGINE_BUILD)/libklang.a
endif
# MAQUINA_AETHER=1: Maquina Aether / Aether FX (AetherHost); the engine is libaether.a (soundscape/Makefile)
ifeq ($(MAQUINA_AETHER),1)
BUILD_CXX_FLAGS += -DMAQUINA_AETHER=1
LINK_FLAGS += $(ENGINE_BUILD)/libaether.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libaether.a
endif
# MAQUINA_SPICE=1: Maquina Spice (SpiceHost); the Open303 engine is libspice.a (open303/Makefile)
ifeq ($(MAQUINA_SPICE),1)
BUILD_CXX_FLAGS += -DMAQUINA_SPICE=1 $(OPEN303_INCLUDES)
LINK_FLAGS += $(ENGINE_BUILD)/libspice.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libspice.a
endif
# MAQUINA_ARRAY=1: Maquina Array (ArrayHost); the engine is libarray.a (array/Makefile),
# Plaits' wavetables come from libklang.a
ifeq ($(MAQUINA_ARRAY),1)
BUILD_CXX_FLAGS += -DMAQUINA_ARRAY=1
LINK_FLAGS += $(ENGINE_BUILD)/libarray.a $(ENGINE_BUILD)/libklang.a
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libarray.a $(ENGINE_BUILD)/libklang.a
endif
# MAQUINA_ELEKTRON=1: Maquina Elektron series (ElektronHost); headless mdLib is libelektron.a
ifeq ($(MAQUINA_ELEKTRON),1)
BUILD_CXX_FLAGS += -DMAQUINA_ELEKTRON=1 $(ELEKTRON_INCLUDES)
LINK_FLAGS += -flto=auto $(ENGINE_BUILD)/libelektron.a -lpthread -ldl
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libelektron.a
endif
BUILD_CXX_FLAGS += -std=gnu++17 -DMAQUINA_VOICE_INDEX=$(MAQUINA_VOICE_INDEX) $(MAQUINA_INCLUDES)
LINK_FLAGS += $(ENGINE_BUILD)/libmaquinaengine.a -lm

# relink when the engine library changes (DPF only tracks the plugin's objects)
$(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libmaquinaengine.a

# LV2 is built as separate DSP + UI binaries (lv2_sep), so a headless host
# such as Machinista never loads the GUI. DSP-only builds use lv2_dsp.
ifeq ($(MAQUINA_NO_UI),true)
TARGETS ?= lv2_dsp clap vst3
else
TARGETS ?= lv2_sep clap vst3 jack
endif

all: $(TARGETS)
