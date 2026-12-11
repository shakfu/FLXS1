# Euclidean sequencer firmware. `make` builds .pio/build/euclid/firmware.hex; `make test` runs the core's host tests.
PIO ?= pio
BUILD := ../.pio/host/euclid
CXX := clang++
SAN := -fsanitize=address,undefined -fno-sanitize-recover=undefined -fno-omit-frame-pointer
CXXFLAGS := -std=gnu++14 -g -O1 -Wall -Wextra -Werror $(SAN) -Isrc/core
CORE := $(wildcard src/core/*.cpp)

.PHONY: all test upload
.DELETE_ON_ERROR:

all:
	$(PIO) run -e euclid

upload:
	$(PIO) run -e euclid -t upload

test: $(BUILD)/test_core
	$(BUILD)/test_core

$(BUILD)/test_core: test/test_core.cpp $(CORE) $(wildcard src/core/*.h) Makefile
	@mkdir -p $(BUILD)
	$(CXX) $(CXXFLAGS) -o $@ test/test_core.cpp $(CORE)
