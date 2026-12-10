# FLXS1
Operating system for the Zetaohm FLXS1

License: GPL v3 (see `License`)

## Building (Linux, macOS)

Requires git, Python 3 and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/).

```
uv tool install platformio    # or: pipx install platformio
make                          # -> .pio/build/teensy31/firmware.hex
make release V=20b8           # -> firmware_files/flxs1_20b8.hex.zip
```

The first `make` initializes the `lib/Encoder` submodule and downloads the toolchain into `packages/`.
