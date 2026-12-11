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
	src/masterClock.cpp src/midiModule.cpp lib/GlobalVariable/src/global.cpp lib/GlobalVariable/src/globalVariable.cpp \
	lib/SerialFlash/SerialFlashDirectory.cpp
OBJS := $(patsubst %.cpp,$(BUILD)/fw/%.o,$(FIRMWARE)) \
	$(BUILD)/core/WString.o $(BUILD)/core/Print.o \
	$(BUILD)/host_stubs.o $(BUILD)/firmware_env.o

# Each target fuzzes for FUZZ_TIME seconds.
FUZZ_TIME ?= 60
FUZZERS := sysex load chain
SEEDS := $(BUILD)/seeds

.PHONY: test fuzz seeds
.DELETE_ON_ERROR:

test: $(BUILD)/test_host $(FUZZERS:%=$(BUILD)/fuzz_%) seeds
	$(BUILD)/test_host
	$(foreach f,$(FUZZERS),$(BUILD)/fuzz_$(f) -runs=0 $(SEEDS)/$(f) &&) true

seeds: $(BUILD)/test_host
	rm -rf $(SEEDS) && mkdir -p $(FUZZERS:%=$(SEEDS)/%)
	$(BUILD)/test_host --seeds $(SEEDS)

# `make fuzz FUZZ_TIME=600`; each corpus grows in .pio/host/corpus/<target> across runs.
fuzz: $(FUZZERS:%=$(BUILD)/fuzz_%) seeds
	$(foreach f,$(FUZZERS),mkdir -p $(BUILD)/corpus/$(f) && \
	  (cd $(BUILD) && ./fuzz_$(f) -max_total_time=$(FUZZ_TIME) -max_len=20000 corpus/$(f) $(SEEDS)/$(f)) &&) true

$(BUILD)/test_host: $(OBJS) $(BUILD)/test_host.o
	$(CXX) $(SAN) $^ -o $@

$(BUILD)/fuzz_%: $(OBJS) $(BUILD)/fuzz_%.o
	$(CXX) $(SAN) -fsanitize=fuzzer $^ -o $@

# The USB and DIN MIDI handlers live in flxs1.ino, which needs the whole device to compile.
# The clock wrapper's two statics move to firmware_env.cpp, so env_reset() can clear them.
HANDLERS := midiSysexHandlerWrapper midiClockPulseHandlerWrapper midiStartContinueHandlerWrapper \
	midiStopHandlerWrapper midiSongPositionPointerWrapper usbMidiRealTimeMessageHandler
$(BUILD)/midi_handlers.inc: $(ROOT)/src/flxs1.ino $(HOST)/Makefile
	@mkdir -p $(@D)
	for h in $(HANDLERS); do \
	  awk "/^void $$h\\(/,/^}/" $< > $@.part && test -s $@.part || { echo "$$h not found in $<"; exit 1; }; \
	  cat $@.part; \
	done > $@.tmp && mv $@.tmp $@
	rm -f $@.part
	sed -i -E '/^ +static uint32_t (last_clock_pulse_cyccnt|avg_cyccnt) = 0;$$/d' $@
	@test $$(grep -c 'static uint32_t' $@) = 0 || { echo "clock wrapper statics not moved"; exit 1; }

$(BUILD)/firmware_env.o: $(BUILD)/midi_handlers.inc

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
