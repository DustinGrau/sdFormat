// SPDX-License-Identifier: MIT

#include <clocale>
#include <cerrno>
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <exception>
#include <string>

#include "errors.h"
#include "card_list.h"
#include "card_target.h"
#include "device_info.h"
#include "format.h"
#include "speed_test.h"
#include "verbose_printf.h"

static void print_help()
{
  puts("sdFormat 2.0.0\n"
       "Usage:\n"
       "  sdFormat --list              Find SD cards.\n"
       "  sdFormat --info PATH         Show card information.\n"
       "  sdFormat --test PATH         Test card speed.\n"
       "  sdFormat [OPTIONS...] PATH   Format the card.\n\n"
       "Use the same PATH from --list for every command.\n"
       "Card access may require sudo (Windows: run as administrator).\n"
       "The speed test needs a mounted card and 64 MiB of free space.\n"
       "It writes, checks, and removes a temporary file; failures may leave it behind.\n"
       "WARNING: Formatting destroys existing data. Back up and unmount first.\n"
       "Formatting does not securely erase data.\n\n"
       "Options:\n"
       "      --list               List SD cards without modifying them.\n"
       "      --info               Inspect the card without modifying it.\n"
       "      --test               Test speed using a temporary 64 MiB file.\n"
       "  -l, --label LABEL        Volume label.\n"
       "  -f, --force-fat32        Force FAT32 for SDXC cards.\n"
       "  -c, --capacity SECTORS   Limit capacity in 512-byte sectors.\n"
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
  const char* path = nullptr;
  bool info_mode = false;
  bool test_mode = false;
  bool list_mode = false;
  bool formatting_option = false;

  for(int i = 1; i < argc; ++i)
  {
    const char* arg = argv[i];
    if(std::strcmp(arg, "-h") == 0 || std::strcmp(arg, "--help") == 0)
    {
      print_help();
      return 0;
    }
    if(std::strcmp(arg, "--list") == 0)
      list_mode = true;
    else if(std::strcmp(arg, "--info") == 0)
      info_mode = true;
    else if(std::strcmp(arg, "--test") == 0)
      test_mode = true;
    else if(std::strcmp(arg, "-b") == 0 || std::strcmp(arg, "--big-clusters") == 0)
    {
      flags.bigClusters = 1;
      formatting_option = true;
    }
    else if(std::strcmp(arg, "-f") == 0 || std::strcmp(arg, "--force-fat32") == 0)
    {
      flags.forceFat32 = 1;
      formatting_option = true;
    }
    else if(std::strcmp(arg, "-v") == 0 || std::strcmp(arg, "--verbose") == 0)
    {
      flags.verbose = 1;
      formatting_option = true;
    }
    else if(std::strcmp(arg, "-l") == 0 || std::strcmp(arg, "--label") == 0 ||
            std::strncmp(arg, "--label=", 8) == 0)
    {
      formatting_option = true;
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
    else if(std::strcmp(arg, "-c") == 0 || std::strcmp(arg, "--capacity") == 0 ||
            std::strncmp(arg, "--capacity=", 11) == 0)
    {
      formatting_option = true;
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
      if(path != nullptr)
      {
        print_help();
        return ERR_INVALID_ARG;
      }
      path = arg;
    }
  }

  if(list_mode && (path != nullptr || info_mode || test_mode || formatting_option))
  {
    std::fputs("Error: --list cannot be combined with a path or other options.\n", stderr);
    return ERR_INVALID_ARG;
  }

  if(path == nullptr && !list_mode)
  {
    print_help();
    return ERR_INVALID_ARG;
  }

  if((info_mode && test_mode) || ((info_mode || test_mode) && formatting_option))
  {
    std::fputs("Error: --info and --test cannot be combined with each other or formatting options.\n", stderr);
    return ERR_INVALID_ARG;
  }

  try
  {
    setVerboseMode(flags.verbose);
    if(list_mode)
      return printSdCards(argv[0]);
    if(info_mode)
      return printDeviceInfo(path);
    if(test_mode)
    {
      std::string directory;
      const int result = resolveSpeedTestPath(path, directory);
      return result == 0 ? runSpeedTest(directory.c_str(), 64ULL * 1024 * 1024, path) : result;
    }
    std::fprintf(stderr, "WARNING: Formatting %s destroys existing data and does not securely erase it.\n", path);
    return formatSd(path, label, flags, override_sectors);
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
