# `make` builds .pio/build/teensy31/firmware.hex. Requires PlatformIO and git.
PIO ?= pio
ENV := teensy31
HEX := .pio/build/$(ENV)/firmware.hex

REL := firmware_files/flxs1_$(V).hex

.PHONY: all clean release test fuzz euclid

all: lib/Encoder/Encoder.h
	@command -v $(PIO) >/dev/null || { echo "PlatformIO not found. Install: uv tool install platformio (or: pipx install platformio)"; exit 1; }
	$(PIO) run -e $(ENV)
	@echo "Built $(HEX)"

# Host build of the SysEx import path under ASan/UBSan (see test/host). Needs clang.
test: all euclid
	$(MAKE) -C test/host test
	$(MAKE) -C euclid test

# Euclidean sequencer firmware (see euclid/README.md).
euclid: lib/Encoder/Encoder.h
	$(MAKE) -C euclid PIO=$(PIO)

# `make fuzz FUZZ_TIME=600` fuzzes SysEx import for that many seconds.
fuzz: all
	$(MAKE) -C test/host fuzz

lib/Encoder/Encoder.h:
	git submodule update --init lib/Encoder

# `make release V=20b8` -> firmware_files/flxs1_20b8.hex.zip
release:
	@test -n "$(V)" || { echo "Usage: make release V=<version>, e.g. V=20b8"; exit 1; }
	@test -z "$$(git status --porcelain --untracked-files=no)" || { echo "Uncommitted changes: commit first, the hex embeds the git revision."; exit 1; }
	@test ! -e $(REL) -a ! -e $(REL).zip || { echo "$(REL) or $(REL).zip already exists."; exit 1; }
	@command -v zip >/dev/null || { echo "zip not found."; exit 1; }
	$(MAKE) all
	cp $(HEX) $(REL)
	cd firmware_files && zip -qm flxs1_$(V).hex.zip flxs1_$(V).hex
	@echo "Released $(REL).zip"

clean:
	$(PIO) run -e $(ENV) -t clean
	$(PIO) run -d euclid -t clean
	rm -rf .pio/host
