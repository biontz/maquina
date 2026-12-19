#!/usr/bin/make -f
# Builds Maquina Array's DSP engine (array/array/engine/ArrayEngine.cpp) as
#   $(ENGINE_BUILD)/libarray.a
# Plaits' wavetable data (plaits::wav_integrated_waves) is linked from libklang.a.
# ENGINE_BUILD and CXX as for drum02/engine (native, aarch64, macOS per arch).
# SPDX-License-Identifier: GPL-3.0-only

MAQUINA_ROOT := $(abspath ..)
ARRAY_ENGINE := $(MAQUINA_ROOT)/array/array/engine
EURORACK := $(MAQUINA_ROOT)/mutable-instruments/third_party/eurorack

CXX ?= c++
AR ?= ar
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine
OBJ := $(ENGINE_BUILD)/array

OWN_CXXFLAGS := -std=gnu++17 -O2 -ffast-math -fPIC -fvisibility=hidden -Wall -Wextra \
	-I$(ARRAY_ENGINE) -I$(EURORACK)

OWN_SRCS := ArrayEngine
OBJS := $(OWN_SRCS:%=$(OBJ)/%.o)
HEADERS := $(wildcard $(ARRAY_ENGINE)/*.hpp)

all: $(ENGINE_BUILD)/libarray.a

$(OBJ)/%.o: $(ARRAY_ENGINE)/%.cpp $(HEADERS)
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CXX) $(OWN_CXXFLAGS) $(CXXFLAGS) -c $< -o $@

$(ENGINE_BUILD)/libarray.a: $(OBJS)
	@echo "Creating $(notdir $@)"
	@rm -f $@
	@$(AR) rcs $@ $^

clean:
	rm -rf $(OBJ) $(ENGINE_BUILD)/libarray.a

.PHONY: all clean
