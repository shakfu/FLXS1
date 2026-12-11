# Host build of the SysEx import path under ASan and UBSan. Run from the top-level Makefile.
# Needs clang with libFuzzer, and the Teensy core that `make` installs into packages/.
ROOT := $(abspath ../..)
HOST := $(abspath .)
BUILD := $(ROOT)/.pio/host
CORE := $(firstword $(wildcard $(ROOT)/packages/framework-arduinoteensy*/cores/teensy3))
CXX := clang++

# -w: the firmware's own warnings are covered by the GCC and clang-tidy runs.
# float-cast-overflow must be recoverable for ubsan.supp to apply; halt_on_error still stops on the rest.
SAN := -fsanitize=address,undefined,fuzzer-no-link -fno-sanitize-recover=undefined \
	-fsanitize-recover=float-cast-overflow -fno-omit-frame-pointer
export UBSAN_OPTIONS := halt_on_error=1:print_stacktrace=1:suppressions=$(HOST)/ubsan.supp
CXXFLAGS := -std=gnu++14 -g -O1 -w $(SAN) \
	-DARDUINO=10813 -DTEENSYDUINO=153 -D__MK20DX256__ \
	-I$(HOST) -I$(HOST)/shim -I$(BUILD) -I$(CORE) -I$(ROOT)/src -I$(ROOT)/lib/GlobalVariable/src \
	-I$(ROOT)/lib/ArduinoJson -I$(ROOT)/lib/SerialFlash

FIRMWARE := src/FlashMemory.cpp src/FlashMemoryCache.cpp src/FlashMemoryUtility.cpp src/serialFlashPrint.cpp \
	src/Sequencer.cpp src/sequencer_util.cpp src/sequencer_note_trigger.cpp \
	lib/GlobalVariable/src/global.cpp lib/GlobalVariable/src/globalVariable.cpp \
	lib/SerialFlash/SerialFlashDirectory.cpp
OBJS := $(patsubst %.cpp,$(BUILD)/fw/%.o,$(FIRMWARE)) \
	$(BUILD)/core/WString.o $(BUILD)/core/Print.o \
	$(BUILD)/host_stubs.o $(BUILD)/firmware_env.o

FUZZ_TIME ?= 60
CORPUS := $(BUILD)/corpus

.PHONY: test fuzz
.DELETE_ON_ERROR:

test: $(BUILD)/test_host $(BUILD)/fuzz_sysex
	$(BUILD)/test_host
	rm -rf $(BUILD)/seeds && mkdir -p $(BUILD)/seeds
	$(BUILD)/test_host --seeds $(BUILD)/seeds
	$(BUILD)/fuzz_sysex -runs=0 $(BUILD)/seeds

# `make fuzz FUZZ_TIME=600`; the corpus grows in .pio/host/corpus across runs.
fuzz: $(BUILD)/test_host $(BUILD)/fuzz_sysex
	mkdir -p $(CORPUS) $(BUILD)/seeds
	$(BUILD)/test_host --seeds $(BUILD)/seeds
	cd $(BUILD) && ./fuzz_sysex -max_total_time=$(FUZZ_TIME) -max_len=20000 $(CORPUS) $(BUILD)/seeds

$(BUILD)/test_host: $(OBJS) $(BUILD)/test_host.o
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/fuzz_sysex: $(OBJS) $(BUILD)/fuzz_sysex.o
	$(CXX) $(SAN) -fsanitize=fuzzer $^ -o $@

# The handler lives in flxs1.ino, which needs the whole device to compile.
$(BUILD)/sysex_handler.inc: $(ROOT)/src/flxs1.ino
	@mkdir -p $(@D)
	awk '/^void midiSysexHandlerWrapper\(/,/^}/' $< > $@
	@test -s $@ || { echo "midiSysexHandlerWrapper not found in $<"; exit 1; }

$(BUILD)/firmware_env.o: $(BUILD)/sysex_handler.inc

$(BUILD)/fw/%.o: $(ROOT)/%.cpp $(HOST)/Makefile $(HOST)/host_json.h
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -include $(HOST)/host_json.h -MMD -c $< -o $@

# Print::printf() casts a pointer to int; __STRICT_ANSI__ compiles it out.
$(BUILD)/core/Print.o: CXXFLAGS += -D__STRICT_ANSI__
$(BUILD)/core/%.o: $(CORE)/%.cpp
	@test -n "$(CORE)" || { echo "Teensy core not installed: run make first."; exit 1; }
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -c $< -o $@

$(BUILD)/%.o: $(HOST)/%.cpp
	@mkdir -p $(@D)
	$(CXX) $(CXXFLAGS) -MMD -c $< -o $@

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
