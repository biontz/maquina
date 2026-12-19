NAME = MaquinaMono
MAQUINA_VOICE_INDEX = 35
MAQUINA_ELEKTRON = 1
ifeq ($(MAQUINA_STEREO_OUT),1)
DPF_BUILD_DIR := $(abspath ../../..)/build/$(NAME)-lv2
ifeq ($(MAQUINA_NO_UI),true)
TARGETS := lv2_dsp
else
TARGETS := lv2_sep
endif
include ../../../common/plugin.mk
BUILD_CXX_FLAGS += -DMAQUINA_STEREO_OUT=1
else
ifeq ($(MAQUINA_NO_UI),true)
TARGETS := clap vst3
else
TARGETS := clap vst3 jack
endif
include ../../../common/plugin.mk
all: build_lv2
.PHONY: build_lv2
build_lv2:
	$(MAKE) MAQUINA_STEREO_OUT=1 all
endif
