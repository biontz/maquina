#!/usr/bin/make -f
# Build Maquina ASR (Ensoniq ASR-10):
#   - Desktop CLAP / VST3 / JACK: 2-in / 8-out (Main + AUX 1-3) + NanoVG UI
#   - LV2 (Desktop & Raspberry Pi aarch64): 2-in / 2-out stereo-folded (MAQUINA_STEREO_OUT=1)
#     Desktop LV2 uses monolithic `lv2` (matching DISTRHO_PLUGIN_WANT_DIRECT_ACCESS=1);
#     Headless Pi LV2 (`MAQUINA_NO_UI=true`) uses `lv2_dsp`.
# SPDX-License-Identifier: GPL-3.0-only

NAME = MaquinaASR
MAQUINA_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))../../..)
ENSONIQ_DIR  := $(MAQUINA_ROOT)/ensoniq
ASR10_DIR    := $(ENSONIQ_DIR)/third_party/asr10

ifeq ($(MAQUINA_ARCH),)
ENGINE_BUILD   ?= $(MAQUINA_ROOT)/build/engine
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin
ifeq ($(MAQUINA_STEREO_OUT),1)
DPF_BUILD_DIR  ?= $(MAQUINA_ROOT)/build/$(NAME)-lv2
else
DPF_BUILD_DIR  ?= $(MAQUINA_ROOT)/build/$(NAME)
endif
else
ENGINE_BUILD   ?= $(MAQUINA_ROOT)/build/engine-$(MAQUINA_ARCH)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin-$(MAQUINA_ARCH)
ifeq ($(MAQUINA_STEREO_OUT),1)
DPF_BUILD_DIR  ?= $(MAQUINA_ROOT)/build/$(MAQUINA_ARCH)/$(NAME)-lv2
else
DPF_BUILD_DIR  ?= $(MAQUINA_ROOT)/build/$(MAQUINA_ARCH)/$(NAME)
endif
endif

FILES_DSP = Plugin.cpp Engine.cpp
ifneq ($(MAQUINA_NO_UI),true)
FILES_UI = UI.cpp
UI_TYPE  = opengl
endif

include $(MAQUINA_ROOT)/dpf/Makefile.plugins.mk

ASR_INCLUDES := -I$(ENSONIQ_DIR)/engine -I$(ASR10_DIR)/src -I$(ASR10_DIR)/musashi

BUILD_CXX_FLAGS += -std=gnu++17 $(ASR_INCLUDES) $(ASR_OPT)
ifeq ($(MAQUINA_NO_UI),true)
BUILD_CXX_FLAGS += -DMAQUINA_NO_UI
endif
ifeq ($(MAQUINA_STEREO_OUT),1)
BUILD_CXX_FLAGS += -DMAQUINA_STEREO_OUT=1
endif

LINK_FLAGS += $(ASR_OPT) $(ENGINE_BUILD)/libensoniq.a -lpthread -lm
$(lv2) $(lv2_dsp) $(clap) $(vst3) $(jack): $(ENGINE_BUILD)/libensoniq.a

ifeq ($(MAQUINA_STEREO_OUT),1)
ifeq ($(MAQUINA_NO_UI),true)
LV2_TARGET := lv2_dsp
else
LV2_TARGET := lv2
endif
all: $(LV2_TARGET)
	@cp $(CURDIR)/zynthpush.json $(DPF_TARGET_DIR)/$(NAME).lv2/zynthpush.json
else
ifeq ($(MAQUINA_NO_UI),true)
TARGETS ?= clap vst3
else
TARGETS ?= clap vst3 jack
endif
NON_LV2_TARGETS := $(filter-out lv2 lv2_dsp lv2_sep,$(TARGETS))
all: $(NON_LV2_TARGETS) build_lv2
.PHONY: build_lv2
build_lv2:
	$(MAKE) MAQUINA_STEREO_OUT=1 all
endif
