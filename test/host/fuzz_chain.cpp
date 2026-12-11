// libFuzzer target: chain playback of a song loaded from a corrupt or foreign flash file.
// Byte 0 picks the clock: 0 internal, 1-5 a gate clock on gate input 1-4 or the clock port,
// 6 DIN MIDI clock, 7 USB MIDI clock.
// The rest becomes the first sector of songData.
#include "firmware_env.h"

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
  env_init();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
  if (size < 1)
    return 0;
  env_reset();
  env_write_file("songData", data + 1, size - 1);
  saveFile.readSongData();
  env_check_globals("after load");
  // 1000 BPM, the UI maximum: a 16-step pattern lasts 240 ms.
  globalObj.tempoX100 = 100000;
  int clock = data[0] % 8;
  if (clock >= 1 && clock <= 5)
  {
    env_set_clock_mode(EXTERNAL_CLOCK_GATE_0 + clock - 1);
    env_gate_clock(clock - 1, 15000); // 4 pulses per beat at 1000 BPM
  }
  else if (clock >= 6)
  {
    int port = clock == 6 ? ENV_MIDI_DIN : ENV_MIDI_USB;
    env_set_clock_mode(clock == 6 ? EXTERNAL_MIDI_35_CLOCK : EXTERNAL_MIDI_USB_CLOCK);
    env_midi_send(port, 0xFA);
    env_midi_clock(port, 2500); // 24 clocks per beat at 1000 BPM
  }
  env_start_chain();
  env_run_clock(2000000);
  env_check_sequences("after chain playback");
  return 0;
}
