#!/usr/bin/make -f
# Builds the trimmed headless Ensoniq ASR-10 emulator core (Musashi 68000 +
# MC68302 + ES5506 OTTO + ES5510 ESP + FDC + SCSI + disk helpers) as
#   $(ENGINE_BUILD)/libensoniq.a
# Works for native (x86_64), Raspberry Pi (aarch64 cross-build), and macOS.
# SPDX-License-Identifier: GPL-3.0-only

MAQUINA_ROOT := $(abspath ..)
ASR10_DIR    := $(MAQUINA_ROOT)/ensoniq/third_party/asr10

CC  ?= cc
CXX ?= c++
AR  ?= ar
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine
OBJ := $(ENGINE_BUILD)/ensoniq

ASR_INC := -I$(ASR10_DIR)/src -I$(ASR10_DIR)/musashi -I$(ASR10_DIR)/musashi/softfloat

# Optional extra optimisation, off by default because release builds must run on any CPU:
#   make ASR_OPT="-march=x86-64-v3 -flto=auto"     (CPUs from about 2015 on, this machine only)
# measured on the emulator: -march=x86-64-v3 about 10 % less CPU, with -flto=auto about 20 %.
# The same value must reach the plugin link (plugins/asr/Makefile reads ASR_OPT too).
ASR_OPT ?=
ifneq ($(findstring -flto,$(ASR_OPT)),)
AR := gcc-ar
endif

ASR_CFLAGS   := -O3 -fPIC -fvisibility=hidden -w $(ASR_OPT) $(ASR_INC)
ASR_CXXFLAGS := -std=gnu++17 -O3 -fPIC -fvisibility=hidden -w $(ASR_OPT) $(ASR_INC)

MUSASHI_C := \
	musashi/m68kcpu.c \
	musashi/m68kstate.c \
	musashi/m68kops.c \
	musashi/m68kdasm.c \
	musashi/softfloat/softfloat.c

CORE_CPP := \
	src/asr10.cpp \
	src/dac_out.cpp \
	src/m68302.cpp \
	src/duart.cpp \
	src/fdc.cpp \
	src/es5506.cpp \
	src/es5510.cpp \
	src/panel.cpp \
	src/scsi.cpp \
	src/raw_disk.cpp \
	src/efe_disk.cpp

OBJS := $(MUSASHI_C:%.c=$(OBJ)/%.o) $(CORE_CPP:%.cpp=$(OBJ)/%.o)

all: $(ENGINE_BUILD)/libensoniq.a

$(OBJ)/%.o: $(ASR10_DIR)/%.c
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CC) $(ASR_CFLAGS) $(EXTRA_CFLAGS) -c $< -o $@

$(OBJ)/%.o: $(ASR10_DIR)/%.cpp
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CXX) $(ASR_CXXFLAGS) $(CXXFLAGS) -c $< -o $@

$(ENGINE_BUILD)/libensoniq.a: $(OBJS)
	@echo "Creating $(notdir $@)"
	@rm -f $@
	@$(AR) rcs $@ $^

clean:
	rm -rf $(OBJ) $(ENGINE_BUILD)/libensoniq.a

.PHONY: all clean
