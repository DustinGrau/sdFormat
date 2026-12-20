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
#include "json.h"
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
       "      --json               Output list, info, or test results as JSON.\n"
       "  -l, --label LABEL        Volume label.\n"
       "  -f, --force-fat32        Force FAT32 for SDXC cards.\n"
       "  -c, --capacity SECTORS   Limit capacity in 512-byte sectors.\n"
       "  -b, --big-clusters       Use larger logical sectors for forced FAT32.\n"
       "  -v, --verbose            Show format details.\n"
#ifdef __APPLE__
       "      --expected-media-id ID  Require the selected macOS card identity.\n"
       "      --unmount            Unmount the card before formatting (macOS).\n"
#endif
       "  -h, --help               Output this help.\n");
}

int main(int argc, char* const argv[])
{
  std::setlocale(LC_CTYPE, "");

  bool json_mode = false;
  const char* json_command = "unknown";
  for(int i = 1; i < argc; ++i)
  {
    if(std::strcmp(argv[i], "-l") == 0 || std::strcmp(argv[i], "--label") == 0 ||
       std::strcmp(argv[i], "-c") == 0 || std::strcmp(argv[i], "--capacity") == 0)
    {
      if(i + 1 < argc) ++i;
      continue;
    }
    if(std::strcmp(argv[i], "--json") == 0) json_mode = true;
    else if(std::strcmp(argv[i], "--list") == 0) json_command = "list";
    else if(std::strcmp(argv[i], "--info") == 0) json_command = "info";
    else if(std::strcmp(argv[i], "--test") == 0) json_command = "test";
  }
  JsonStatus json_status;
  JsonStatus* const json = json_mode ? &json_status : nullptr;
  const auto invalid = [&](const char* message, bool help) {
    if(json)
    {
      jsonError(json, "invalid_arguments", message);
      printJsonFailure(json_command, *json);
    }
    else if(help)
      print_help();
    else
      std::fprintf(stderr, "%s\n", message);
    return ERR_INVALID_ARG;
  };

  ArgFlags flags{};
  std::string label;
  u64 override_sectors = 0;
  u64 expected_media_id = 0;
  bool unmount = false;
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
      if(json) return invalid("--help cannot be combined with --json.", false);
      print_help();
      return 0;
    }
    if(std::strcmp(arg, "--json") == 0)
      continue;
    else if(std::strcmp(arg, "--list") == 0)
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
#ifdef __APPLE__
    else if(std::strcmp(arg, "--unmount") == 0)
    {
      formatting_option = true;
      unmount = true;
    }
    else if(std::strcmp(arg, "--expected-media-id") == 0)
    {
      formatting_option = true;
      if(++i >= argc) return invalid("A card identity is required.", false);
      char* end = nullptr;
      errno = 0;
      const char* text = argv[i];
      expected_media_id = std::strtoull(text, &end, 10);
      if(errno != 0 || end == text || *end != '\0' || expected_media_id == 0 ||
         text[0] < '0' || text[0] > '9')
        return invalid("Invalid card identity.", false);
    }
#endif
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
        return invalid("A label is required.", true);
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
        return invalid("A capacity is required.", true);
      }
      errno = 0;
      override_sectors = std::strtoull(text, &end, 0);
      if(errno != 0 || end == text || *end != '\0' ||
         override_sectors == 0 || override_sectors > (1ull << 32))
      {
        return invalid("Error: Capacity 0 or out of range.", false);
      }
    }
    else if(arg[0] == '-')
    {
      return invalid("Unknown option.", true);
    }
    else
    {
      if(path != nullptr)
      {
        return invalid("Only one path may be specified.", true);
      }
      path = arg;
    }
  }

  if(list_mode && (path != nullptr || info_mode || test_mode || formatting_option))
  {
    return invalid("Error: --list cannot be combined with a path or other options.", false);
  }

  if(path == nullptr && !list_mode)
  {
    return invalid("A path is required.", true);
  }

  if((info_mode && test_mode) || ((info_mode || test_mode) && formatting_option))
  {
    return invalid("Error: --info and --test cannot be combined with each other or formatting options.", false);
  }
  if(json && !list_mode && !info_mode && !test_mode)
    return invalid("--json supports --list, --info, and --test only.", false);

  try
  {
    setVerboseMode(flags.verbose);
    int result = 0;
    if(list_mode)
      result = printSdCards(argv[0], json);
    else if(info_mode)
      result = printDeviceInfo(path, json);
    else if(test_mode)
    {
      std::string directory;
      result = resolveSpeedTestPath(path, directory, json);
      if(result == 0)
        result = runSpeedTest(directory.c_str(), 64ULL * 1024 * 1024, path, json);
    }
    else
    {
      std::fprintf(stderr, "WARNING: Formatting %s destroys existing data and does not securely erase it.\n", path);
      return formatSd(path, label, flags, override_sectors, expected_media_id, unmount);
    }
    if(json && result != 0) printJsonFailure(json_command, *json);
    return result;
  }
  catch(const std::exception& e)
  {
    std::fprintf(stderr, "An exception occurred: what(): '%s'\n", e.what());
    if(json)
    {
      json_status = {};
      jsonError(json, "exception", "An unexpected error occurred; see standard error.");
      printJsonFailure(json_command, *json);
    }
    return ERR_EXCEPTION;
  }
  catch(...)
  {
    std::fputs("Unknown exception. Aborting...\n", stderr);
    if(json)
    {
      json_status = {};
      jsonError(json, "exception", "An unexpected error occurred; see standard error.");
      printJsonFailure(json_command, *json);
    }
    return ERR_UNK_EXCEPTION;
  }
}
