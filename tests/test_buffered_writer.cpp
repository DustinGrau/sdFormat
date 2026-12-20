// SPDX-License-Identifier: MIT

#include <cerrno>
#include <cstdio>
#include "buffered_fs_writer.h"

static int write_result = 0;
static int close_result = 0;
static int close_calls = 0;

int BlockDev::write(const void*, u64, u64) noexcept
{
  return write_result;
}

int BlockDev::close() noexcept
{
  ++close_calls;
  return close_result;
}

int main()
{
  const unsigned char byte = 0;
  for(int scenario = 0; scenario < 3; ++scenario)
  {
    BufferedFsWriter writer;
    if(writer.write(&byte, 1) != 0)
      return 1;
    write_result = scenario == 2 ? ENOSPC : 0;
    close_result = scenario == 0 ? 0 : EIO;
    const int expected = scenario == 0 ? 0 : scenario == 1 ? EIO : ENOSPC;
    if(writer.close() != expected || close_calls != scenario + 1)
    {
      std::fprintf(stderr, "Buffered writer did not propagate the write or close error.\n");
      return 1;
    }
  }
  return 0;
}
