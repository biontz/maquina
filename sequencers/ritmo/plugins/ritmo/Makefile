#!/usr/bin/make -f
# Maquina Ritmo - a MIDI drum pattern generator (no audio, no engine library:
# the engine is header-only, sequencers/ritmo/engine/), so not common/plugin.mk.
NAME = MaquinaRitmo

MAQUINA_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))../../../..)
include $(MAQUINA_ROOT)/common/paths.mk

# MAQUINA_ARCH: empty for a native build, e.g. "aarch64" for a cross build
ifeq ($(MAQUINA_ARCH),)
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin
else
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(MAQUINA_ARCH)/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin-$(MAQUINA_ARCH)
endif

FILES_DSP = Plugin.cpp

include $(MAQUINA_ROOT)/dpf/Makefile.plugins.mk

BUILD_CXX_FLAGS += -std=gnu++17 -I$(RITMO_DIR)/engine

TARGETS ?= lv2_dsp clap vst3

all: $(TARGETS)
