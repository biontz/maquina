#!/usr/bin/make -f
# Builds Robin Schmidt's Open303 DSP engine (Maquina Spice) as
#   $(ENGINE_BUILD)/libspice.a
# ENGINE_BUILD and CXX as for drum02/engine (native, aarch64, macOS per arch).

MAQUINA_ROOT := $(abspath ..)
OPEN303_DIR  := $(MAQUINA_ROOT)/open303/spice/third_party/open303

CC  ?= cc
CXX ?= c++
AR  ?= ar
ENGINE_BUILD ?= $(MAQUINA_ROOT)/build/engine
OBJ := $(ENGINE_BUILD)/spice

SPICE_WARN := -Wno-deprecated-declarations -Wno-unused-parameter -Wno-unused-variable -Wno-write-strings
SPICE_CXXFLAGS := -std=gnu++17 -O3 -fPIC -fvisibility=hidden -I$(OPEN303_DIR) $(SPICE_WARN)
SPICE_CFLAGS   := -O3 -fPIC -fvisibility=hidden -I$(OPEN303_DIR)

DSP_CPP := $(filter-out $(OPEN303_DIR)/rosic_NumberManipulations.cpp, $(wildcard $(OPEN303_DIR)/*.cpp))
DSP_OBJ := $(patsubst $(OPEN303_DIR)/%.cpp,$(OBJ)/%.o,$(DSP_CPP)) $(OBJ)/fft4g.o

all: $(ENGINE_BUILD)/libspice.a

$(OBJ)/%.o: $(OPEN303_DIR)/%.cpp
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CXX) $(SPICE_CXXFLAGS) $(CXXFLAGS) -c $< -o $@

$(OBJ)/fft4g.o: $(OPEN303_DIR)/fft4g.c
	@mkdir -p $(dir $@)
	@echo "Compiling $(notdir $<)"
	@$(CC) $(SPICE_CFLAGS) $(EXTRA_CFLAGS) -c $< -o $@

$(ENGINE_BUILD)/libspice.a: $(DSP_OBJ)
	@echo "Creating $(notdir $@)"
	@rm -f $@
	@$(AR) rcs $@ $^

clean:
	rm -rf $(OBJ) $(ENGINE_BUILD)/libspice.a

.PHONY: all clean
