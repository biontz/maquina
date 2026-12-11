#!/usr/bin/make -f
# Maquina CV Tools: shared code tests.
#   make -C cvtools test
# SPDX-License-Identifier: GPL-3.0-only

CXX ?= c++
BUILD ?= ../build/cvtools
TEST_CXXFLAGS := -std=gnu++17 -O2 -Wall -Wextra -Icommon -Itests

REF_OBJS := $(BUILD)/ref_es5.o $(BUILD)/ref_esx8cv.o

# The reference sources are compiled as they are, warnings off.
$(BUILD)/ref_%.o: tests/ref_%.cpp tests/reference/*.cpp tests/reference/m_pd.h
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) -w -c $< -o $@

$(BUILD)/test_encoders: tests/test_encoders.cpp common/EsEncoders.hpp $(REF_OBJS)
	$(CXX) $(TEST_CXXFLAGS) tests/test_encoders.cpp $(REF_OBJS) -o $@

$(BUILD)/test_bus: tests/test_bus.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_bus.cpp -o $@ -lrt

$(BUILD)/test_esout: tests/test_esout.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_esout.cpp -o $@ -lrt

$(BUILD)/test_macro: tests/test_macro.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_macro.cpp -o $@ -lrt

$(BUILD)/test_voice: tests/test_voice.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_voice.cpp -o $@ -lrt

$(BUILD)/test_presets: tests/test_presets.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_presets.cpp -o $@

$(BUILD)/test_calibration: tests/test_calibration.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_calibration.cpp -o $@

$(BUILD)/test_clock: tests/test_clock.cpp $(wildcard common/*.hpp)
	@mkdir -p $(dir $@)
	$(CXX) $(TEST_CXXFLAGS) tests/test_clock.cpp -o $@ -lrt

test: $(BUILD)/test_encoders $(BUILD)/test_bus $(BUILD)/test_esout $(BUILD)/test_macro $(BUILD)/test_voice $(BUILD)/test_clock $(BUILD)/test_calibration $(BUILD)/test_presets
	$(BUILD)/test_encoders
	$(BUILD)/test_bus
	$(BUILD)/test_esout
	$(BUILD)/test_macro
	$(BUILD)/test_voice
	$(BUILD)/test_clock
	$(BUILD)/test_calibration
	$(BUILD)/test_presets

clean:
	rm -rf $(BUILD)

.PHONY: test clean
