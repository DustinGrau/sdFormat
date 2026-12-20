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
    cards.push_back({"/dev/disk2", 2048, {"/Volumes/Card"}});
    cards.push_back({"/dev/disk1", 1024, {}});
    cards.push_back({"/dev/disk3", std::nullopt, {}, false});
  }
  return scenario == 2 ? 1 : 0;
}

int main()
{
  std::ostringstream output;
  std::streambuf* previous = std::cout.rdbuf(output.rdbuf());

  const int empty_result = printSdCards();
  const std::string empty = output.str();
  output.str("");
  output.clear();

  scenario = 1;
  const int list_result = printSdCards();
  const std::string list = output.str();
  output.str("");
  output.clear();

  scenario = 2;
  const int error_result = printSdCards();
  const std::string error_output = output.str();
  std::cout.rdbuf(previous);

  if(empty_result != 0 || empty.find("No SD cards positively identified") == std::string::npos ||
     empty.find("may not appear") == std::string::npos ||
     list_result != 0 || list.find("/dev/disk1") == std::string::npos ||
     list.find("/dev/disk2") == std::string::npos ||
     list.find("/dev/disk1") > list.find("/dev/disk2") ||
     list.find("2048 bytes") == std::string::npos ||
     list.find("Mounted volume: /Volumes/Card") == std::string::npos ||
     list.find("Size: unavailable") == std::string::npos ||
     list.find("Mounted volumes: unavailable or incomplete") == std::string::npos ||
     error_result == 0 || !error_output.empty())
  {
    std::cerr << "Unexpected SD card listing output or error handling.\n";
    return 1;
  }
  return 0;
}
