// libFuzzer target: song and global settings loads from a corrupt or foreign flash file.
// Byte 0 selects the file (even: songData, odd: globData); the rest becomes its first sector.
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
  bool song = (data[0] & 1) == 0;
  env_write_file(song ? "songData" : "globData", data + 1, size - 1);
  if (song)
    saveFile.readSongData();
  else
    saveFile.readGlobalData();
  env_check_globals("after load");
  return 0;
}
