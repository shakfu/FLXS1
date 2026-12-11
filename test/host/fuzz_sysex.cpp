// libFuzzer target: SysEx pattern import, from the USB MIDI handler through
// deserializePattern() and the flash cache, then playback of the result.
// The input is a stream of SysEx messages; each ends at its 0xF7 byte.
#include "firmware_env.h"

static const int MAX_MESSAGES = 16;

extern "C" int LLVMFuzzerInitialize(int *, char ***)
{
  env_init();
  return 0;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
  env_reset();
  globalObj.sysex_status = SYSEX_READYFORDATA;

  int messages = 0;
  size_t start = 0;
  for (size_t i = 0; i < size && messages < MAX_MESSAGES; i++)
  {
    if (data[i] == 0xF7 || i == size - 1)
    {
      env_receive_sysex(data + start, i + 1 - start);
      start = i + 1;
      messages++;
    }
  }
  env_check_sequences("after import");

  if (!env_drain_cache())
  {
    fprintf(stderr, "cache did not flush\n");
    abort();
  }
  env_play(64);
  env_check_sequences("after playback");
  return 0;
}
