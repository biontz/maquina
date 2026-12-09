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

include $(MAQUINA_ROOT)/dpf/Makefile.plugins.mk

BUILD_CXX_FLAGS += -std=gnu++17 -I$(MAQUINA_ROOT)/cvtools/common
LINK_FLAGS += -lrt -lpthread

# No plugin GUI yet: hosts show their generic parameter view (Zynthian always does).
TARGETS ?= lv2_dsp clap vst3

all: $(TARGETS)
