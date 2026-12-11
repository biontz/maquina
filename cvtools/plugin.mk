# plugin.mk - shared Makefile part for the Maquina CV Tools plugins.
# Set NAME, then include this file. MAQUINA_ARCH / MAQUINA_NO_UI as for the
# voice plugins (common/plugin.mk): the Pi build is DSP-only.
# SPDX-License-Identifier: GPL-3.0-only

MAQUINA_ROOT := $(abspath $(dir $(lastword $(MAKEFILE_LIST)))..)

ifeq ($(MAQUINA_ARCH),)
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin
else
DPF_BUILD_DIR ?= $(MAQUINA_ROOT)/build/$(MAQUINA_ARCH)/$(NAME)
DPF_TARGET_DIR ?= $(MAQUINA_ROOT)/bin-$(MAQUINA_ARCH)
endif

FILES_DSP = Plugin.cpp

# The editor (cvtools/ui/CvEditor.hpp, Graphene look from common/ui) for
# plugins that have a UI.cpp; MAQUINA_NO_UI=true: DSP-only (Raspberry Pi).
ifneq ($(MAQUINA_NO_UI),true)
ifneq ($(wildcard UI.cpp),)
FILES_UI = UI.cpp
UI_TYPE = opengl
CV_HAS_UI = true
endif
endif

include $(MAQUINA_ROOT)/dpf/Makefile.plugins.mk

BUILD_CXX_FLAGS += -std=gnu++17 -I$(MAQUINA_ROOT)/cvtools/common -I$(MAQUINA_ROOT)/cvtools/ui -I$(MAQUINA_ROOT)/common
ifeq ($(CV_HAS_UI),true)
BUILD_CXX_FLAGS += -DMAQUINA_THEME=2 -DMAQUINA_VOICE_INDEX=-1
else
BUILD_CXX_FLAGS += -DMAQUINA_NO_UI
endif
LINK_FLAGS += -lrt -lpthread

# Zynthian / the Pi: DSP-only, hosts show their generic parameter view.
ifeq ($(CV_HAS_UI),true)
TARGETS ?= lv2_sep clap vst3
else
TARGETS ?= lv2_dsp clap vst3
endif

all: $(TARGETS)
