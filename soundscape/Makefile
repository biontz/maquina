#!/usr/bin/make -f
# Builds Maquina Aether / Aether FX's engine (soundscape/aether/engine/*.cpp) as
#   $(ENGINE_BUILD)/libaether.a
# ENGINE_BUILD and CXX as for drum02/engine (native, aarch64, macOS per arch).
# SPDX-License-Identifier: GPL-3.0-only

MAQUINA_ROOT := $(abspath ..)
AETHER_ENGINE := $(MAQUINA_ROOT)/soundscape/aether/engine

CXX ?= c++
AR ?= ar
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine
OBJ := $(ENGINE_BUILD)/aether

OWN_CXXFLAGS := -std=gnu++17 -O2 -ffast-math -fPIC -fvisibility=hidden -Wall -Wextra \
	-I$(AETHER_ENGINE)

OWN_SRCS := AetherEngine
OBJS := $(OWN_SRCS:%=$(OBJ)/%.o)
HEADERS := $(wildcard $(AETHER_ENGINE)/*.hpp)

all: $(ENGINE_BUILD)/libaether.a

$(OBJ)/%.o: $(AETHER_ENGINE)/%.cpp $(HEADERS)
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CXX) $(OWN_CXXFLAGS) $(CXXFLAGS) -c $< -o $@

$(ENGINE_BUILD)/libaether.a: $(OBJS)
	@echo "Creating $(notdir $@)"
	@rm -f $@
	@$(AR) rcs $@ $^

clean:
	rm -rf $(OBJ) $(ENGINE_BUILD)/libaether.a

.PHONY: all clean
