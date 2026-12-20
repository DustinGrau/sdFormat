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
#include "device_info.h"
#include "format.h"
#include "speed_test.h"
#include "verbose_printf.h"

static void print_help()
{
  puts("sdFormat 2.0.0\n"
       "Usage:\n"
       "  sdFormat --list                List identified SD cards.\n"
       "  sdFormat [OPTIONS...] DEVICE   Format the whole card.\n"
       "  sdFormat --info PATH           Inspect a device or disk image.\n"
       "  sdFormat --test DIRECTORY      Test a mounted filesystem.\n\n"
       "Start with --list to find your card and see commands for it.\n"
#ifdef _WIN32
       "From the folder containing sdFormat, run: .\\sdFormat.exe --list\n"
#else
       "From the folder containing sdFormat, run: ./sdFormat --list\n"
#endif
       "For --info or formatting, use the listed card device.\n"
       "For --test, use the listed mounted card folder, not the card device.\n"
       "The speed test writes and verifies a 256 MiB temporary file, then removes it.\n"
       "An interrupted test or cleanup failure may leave the file behind.\n\n"
       "WARNING: Formatting destroys existing data on the selected device.\n"
       "Formatting does not securely erase data. Back up your data first.\n\n"
       "DEVICE identifies the entire card, not a mounted folder or partition:\n"
       "  Linux: /dev/sdX or /dev/mmcblkN  (identify with lsblk)\n"
       "  macOS: /dev/diskN                (identify with diskutil list)\n"
       "  Windows: \\\\.\\PhysicalDriveN       (identify with Get-Disk)\n"
       "Replace X or N with your card's actual identifier. Verify carefully.\n"
       "Formatting requires administrator/root access and unmounted volumes.\n\n"
       "For --info, PATH may also be a mounted directory on macOS, such as\n"
       "/Volumes/SDCARD; this inspects the volume, not the whole card.\n"
       "Device access may require administrator/root access. On Windows,\n"
       "disk image paths must be absolute.\n"
       "For --test, DIRECTORY is a writable folder on the mounted card, such as\n"
       "/Volumes/SDCARD, /media/USER/SDCARD, or E:\\ on Windows. Run --list\n"
       "to find mounted card folders; do not use the card device for --test.\n\n"
       "Options:\n"
       "      --list               List SD cards without modifying them.\n"
       "      --info               Inspect a device without modifying it.\n"
       "      --test               Test speed using a temporary 256 MiB file.\n"
       "  -l, --label LABEL        Volume label.\n"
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
      if(device != nullptr)
      {
        print_help();
        return ERR_INVALID_ARG;
      }
      device = arg;
    }
  }

  if(list_mode && (device != nullptr || info_mode || test_mode || formatting_option))
  {
    std::fputs("Error: --list cannot be combined with a path or other options.\n", stderr);
    return ERR_INVALID_ARG;
  }

  if(device == nullptr && !list_mode)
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
      return printDeviceInfo(device);
    if(test_mode)
      return runSpeedTest(device, 256ULL * 1024 * 1024);
    std::fprintf(stderr, "WARNING: Formatting %s destroys existing data and does not securely erase it.\n", device);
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
