#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "card_list.h"
#include "card_target.h"
#include "json.h"

static int scenario = 0;

#ifdef _WIN32
static const char* const card_path = "\\\\.\\PhysicalDrive2";
#else
static const char* const card_path = "/dev/sdformat-test-card";
#endif

int findSdCards(std::vector<SdCard>& cards)
{
  if(scenario == 1)
    cards.push_back({card_path, 1024, {"/first"}});
  else if(scenario == 2)
    cards.push_back({card_path, 1024, {"/first", "/second"}});
  else if(scenario == 3)
    cards.push_back({card_path, 1024, {}});
  else if(scenario == 4)
    cards.push_back({card_path, 1024, {"/first"}, false});
  else if(scenario == 5)
    return 1;
  return 0;
}

int main()
{
  std::string directory;
  if(resolveSpeedTestPath(".", directory) != 0 || directory != ".")
  {
    std::cerr << "An existing folder was not accepted.\n";
    return 1;
  }
  scenario = 1;
  if(resolveSpeedTestPath(card_path, directory) != 0 || directory != "/first")
  {
    std::cerr << "The card path did not resolve to its mounted location.\n";
    return 1;
  }
  scenario = 2;
  std::ostringstream warning;
  std::streambuf* previous_error = std::cerr.rdbuf(warning.rdbuf());
  const int multiple_result = resolveSpeedTestPath(card_path, directory);
  std::cerr.rdbuf(previous_error);
  if(multiple_result != 0 || directory != "/first" ||
     warning.str().find("Multiple locations found; testing the first: /first") == std::string::npos)
  {
    std::cerr << "Multiple locations were not reported or the first was not selected.\n";
    return 1;
  }
  JsonStatus json;
  if(resolveSpeedTestPath(card_path, directory, &json) != 0 ||
     json.warnings.empty() || json.warnings.front().find("/first") == std::string::npos)
  {
    std::cerr << "Multiple locations were not included in the JSON warnings.\n";
    return 1;
  }
  scenario = 3;
  JsonStatus not_mounted;
  if(resolveSpeedTestPath(card_path, directory, &not_mounted) == 0 ||
     not_mounted.code != "card_not_mounted")
  {
    std::cerr << "A missing mount did not produce the expected error code.\n";
    return 1;
  }
  for(scenario = 3; scenario <= 5; ++scenario)
  {
    directory.clear();
    if(resolveSpeedTestPath(card_path, directory) == 0)
    {
      std::cerr << "An unavailable or incomplete card was accepted.\n";
      return 1;
    }
  }
  scenario = 0;
  if(resolveSpeedTestPath(card_path, directory) == 0)
  {
    std::cerr << "An unidentified card was accepted.\n";
    return 1;
  }
  return 0;
}
