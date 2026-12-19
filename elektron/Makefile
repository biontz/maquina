#!/usr/bin/make -f
# Build gearmulator-md-mm's headless mdLib and pack its static dependency chain
# into build/engine/libelektron.a.
# SPDX-License-Identifier: GPL-3.0-only

MAQUINA_ROOT := $(abspath $(CURDIR)/..)
ifeq ($(MAQUINA_ARCH),)
ENGINE_DIR := $(MAQUINA_ROOT)/build/engine
else
ENGINE_DIR := $(MAQUINA_ROOT)/build/engine-$(MAQUINA_ARCH)
endif

CMAKE_DIR := $(ENGINE_DIR)/elektron-cmake
PGO_DIR   := $(ENGINE_DIR)/elektron-pgo
TARGET    := $(ENGINE_DIR)/libelektron.a
NPROC     := $(shell nproc 2>/dev/null || echo 4)
AR_LTO    := $(shell command -v gcc-ar 2>/dev/null || echo $(AR))
MAQUINA_ELEKTRON_MARCH ?= native
MAQUINA_ELEKTRON_LTO   ?= ON
MAQUINA_ELEKTRON_PGO   ?= none

CMAKE_OPTS := -DCMAKE_BUILD_TYPE=Release \
	-DMAQUINA_ELEKTRON_MARCH=$(MAQUINA_ELEKTRON_MARCH) \
	-DMAQUINA_ELEKTRON_LTO=$(MAQUINA_ELEKTRON_LTO) \
	-DMAQUINA_ELEKTRON_PGO=$(MAQUINA_ELEKTRON_PGO) \
	-DMAQUINA_ELEKTRON_PGO_DIR=$(PGO_DIR)

.PHONY: all clean pgo-gen pgo-use

all: $(TARGET)

$(CMAKE_DIR)/CMakeCache.txt: CMakeLists.txt
	@mkdir -p $(CMAKE_DIR)
	cmake -S $(CURDIR) -B $(CMAKE_DIR) $(CMAKE_OPTS)

$(TARGET): $(CMAKE_DIR)/CMakeCache.txt
	cmake --build $(CMAKE_DIR) --target mdLib -j$(NPROC)
	@mkdir -p $(ENGINE_DIR)
	@rm -f $@ $@.mri
	@echo "create $@" > $@.mri
	@for lib in $$(find $(CMAKE_DIR) -name '*.a' | sort); do \
		echo "addlib $$lib" >> $@.mri; \
	done
	@echo "save" >> $@.mri
	@echo "end" >> $@.mri
	$(AR_LTO) -M < $@.mri
	@rm -f $@.mri
	@echo "Built $@ ($$(du -h $@ | cut -f1))"

pgo-gen:
	rm -rf $(CMAKE_DIR) $(PGO_DIR) $(TARGET)
	$(MAKE) MAQUINA_ELEKTRON_PGO=generate MAQUINA_ELEKTRON_LTO=ON all

pgo-use:
	rm -rf $(CMAKE_DIR) $(TARGET)
	$(MAKE) MAQUINA_ELEKTRON_PGO=use MAQUINA_ELEKTRON_LTO=ON all

clean:
	rm -rf $(CMAKE_DIR) $(TARGET)
