# FLXS1
Operating system for the Zetaohm FLXS1

MIT license

www.zetaohm.com

Send me a message if you want access to the hardware files. Working on putting all that in another repo. 

## Building (Linux, macOS)

Requires git, Python 3 and [PlatformIO Core](https://docs.platformio.org/en/latest/core/installation/).

```
uv tool install platformio    # or: pipx install platformio
make                          # -> .pio/build/teensy31/firmware.hex
make release V=20b8           # -> firmware_files/flxs1_20b8.hex and .hex.zip
```

The first `make` initializes the `lib/Encoder` submodule and downloads the toolchain into `packages/`.
