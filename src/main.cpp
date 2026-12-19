// SPDX-License-Identifier: MIT

#include <clocale>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>

#include "errors.h"
#include "format.h"
#include "verbose_printf.h"

static void print_help()
{
  puts("sdFormat 2.0.0\n"
       "Usage: sdFormat [OPTIONS...] DEVICE\n\n"
       "Options:\n"
       "  -l, --label LABEL        Volume label.\n"
       "  -e, --erase TYPE         Erase the whole card (trim or secure).\n"
       "  -f, --force-fat32        Force FAT32 for SDXC cards.\n"
       "  -c, --capacity SECTORS   Override capacity for test devices.\n"
       "  -b, --big-clusters       Use larger logical sectors for forced FAT32.\n"
       "  -v, --verbose            Show format details.\n"
       "  -h, --help               Output this help.\n");
}

int main(int argc, char* const argv[])
{
  std::setlocale(LC_CTYPE, "");

  ArgFlags flags{};
  std::string label;
  u64 override_sectors = 0;
  const char* device = nullptr;

  for(int i = 1; i < argc; ++i)
  {
    const char* arg = argv[i];
    if(std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0)
    {
      print_help();
      return 0;
    }
    if(std::strcmp(arg, "-b") == 0 || std::strcmp(arg, "--big-clusters") == 0)
      flags.bigClusters = 1;
    else if(std::strcmp(arg, "-f") == 0 || std::strcmp(arg, "--force-fat32") == 0)
      flags.forceFat32 = 1;
    else if(std::strcmp(arg, "-v") == 0 || std::strcmp(arg, "--verbose") == 0)
      flags.verbose = 1;
    else if(std::strcmp(arg, "-l") == 0 || std::strcmp(arg, "--label") == 0 ||
            std::strncmp(arg, "--label=", 8) == 0)
    {
      if(std::strncmp(arg, "--label=", 8) == 0)
        label = arg + 8;
      else if(++i < argc)
        label = argv[i];
      else
      {
        print_help();
        return ERR_INVALID_ARG;
      }
    }
    else if(std::strcmp(arg, "-e") == 0 || std::strcmp(arg, "--erase") == 0 ||
            std::strncmp(arg, "--erase=", 8) == 0)
    {
      const char* erase_type = nullptr;
      if(std::strncmp(arg, "--erase=", 8) == 0)
        erase_type = arg + 8;
      else if(++i < argc)
        erase_type = argv[i];
      if(erase_type != nullptr && std::strcmp(erase_type, "trim") == 0)
        flags.erase = 1;
      else if(erase_type != nullptr && std::strcmp(erase_type, "secure") == 0)
        flags.secErase = 1;
      else
      {
        std::fprintf(stderr, "Error: Invalid erase type.\n");
        return ERR_INVALID_ARG;
      }
    }
    else if(std::strcmp(arg, "-c") == 0 || std::strcmp(arg, "--capacity") == 0 ||
            std::strncmp(arg, "--capacity=", 11) == 0)
    {
      char* end = nullptr;
      const char* text = nullptr;
      if(std::strncmp(arg, "--capacity=", 11) == 0)
        text = arg + 11;
      else if(++i < argc)
        text = argv[i];
      else
      {
        print_help();
        return ERR_INVALID_ARG;
      }
      errno = 0;
      override_sectors = std::strtoull(text, &end, 0);
      if(errno != 0 || end == text || *end != '\0' ||
         override_sectors == 0 || override_sectors > (1ull << 32))
      {
        std::fprintf(stderr, "Error: Capacity 0 or out of range.\n");
        return ERR_INVALID_ARG;
      }
    }
    else if(arg[0] == '-')
    {
      print_help();
      return ERR_INVALID_ARG;
    }
    else
    {
      if(device != nullptr)
      {
        print_help();
        return ERR_INVALID_ARG;
      }
      device = arg;
    }
  }

  if(device == nullptr)
  {
    print_help();
    return ERR_INVALID_ARG;
  }

  try
  {
    setVerboseMode(flags.verbose);
    return formatSd(device, label, flags, override_sectors);
  }
  catch(const std::exception& e)
  {
    std::fprintf(stderr, "An exception occurred: what(): '%s'\n", e.what());
    return ERR_EXCEPTION;
  }
  catch(...)
  {
    std::fputs("Unknown exception. Aborting...\n", stderr);
    return ERR_UNK_EXCEPTION;
  }
}
