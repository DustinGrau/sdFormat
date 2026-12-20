#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "card_list.h"

static int scenario = 0;

int findSdCards(std::vector<SdCard>& cards)
{
  if(scenario == 1)
  {
    cards.push_back({"/dev/disk2", 2048, {"/Volumes/My Card's"}});
    cards.push_back({"/dev/disk1", 1024, {}});
    cards.push_back({"/dev/disk3", std::nullopt, {}, false});
  }
  return scenario == 2 ? 1 : 0;
}

int main()
{
  std::ostringstream output;
  std::streambuf* previous = std::cout.rdbuf(output.rdbuf());

  const int empty_result = printSdCards("./sdFormat's");
  const std::string empty = output.str();
  output.str("");
  output.clear();

  scenario = 1;
  const int list_result = printSdCards("./sdFormat's");
  const std::string list = output.str();
  output.str("");
  output.clear();

  scenario = 2;
  const int error_result = printSdCards("./sdFormat's");
  const std::string error_output = output.str();
  std::cout.rdbuf(previous);

  if(empty_result != 0 || empty.find("No SD cards positively identified") == std::string::npos ||
     empty.find("may not appear") == std::string::npos ||
     list_result != 0 || list.find("/dev/disk1") == std::string::npos ||
     list.find("/dev/disk2") == std::string::npos ||
     list.find("/dev/disk1") > list.find("/dev/disk2") ||
     list.find("Card device (for --info or formatting): /dev/disk2") == std::string::npos ||
     list.find("2048 bytes") == std::string::npos ||
     list.find("Mounted card folder (for --test): /Volumes/My Card's") == std::string::npos ||
     list.find("needs 256 MiB free") == std::string::npos ||
     list.find("Size: unavailable") == std::string::npos ||
     list.find("Mounted card folders (for --test): unavailable or incomplete") == std::string::npos ||
     error_result == 0 || !error_output.empty())
  {
    std::cerr << "Unexpected SD card listing output or error handling.\n";
    return 1;
  }
#ifdef _WIN32
  if(list.find("& './sdFormat''s' --test '/Volumes/My Card''s'") == std::string::npos ||
     list.find("& './sdFormat''s' --info '/dev/disk2'") == std::string::npos)
#else
  if(list.find("'./sdFormat'\\''s' --test '/Volumes/My Card'\\''s'") == std::string::npos ||
     list.find("sudo './sdFormat'\\''s' --info '/dev/disk2'") == std::string::npos)
#endif
  {
    std::cerr << "Card commands were not quoted correctly.\n";
    return 1;
  }
  return 0;
}
