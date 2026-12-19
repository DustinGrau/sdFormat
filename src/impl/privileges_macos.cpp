// SPDX-License-Identifier: MIT

#include <unistd.h>
#include <cstdlib>
#include "verbose_printf.h"

void dropPrivileges(void)
{
  const int uid = getuid();
  if(uid == -1)
    std::abort();
  if(uid != 0)
  {
    verbosePuts("Dropping privileges...");
    if(setgid(getgid()) == -1)
      std::abort();
    if(setuid(uid) == -1)
      std::abort();
  }
}
