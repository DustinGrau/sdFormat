#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#include "card_list.h"
#include "json.h"

static int scenario = 0;

int findSdCards(std::vector<SdCard>& cards)
{
  if(scenario == 1)
  {
    cards.push_back({"/dev/disk2", 2048, {"/Volumes/Card 1", "/Volumes/Card 2"}});
    cards.push_back({"/dev/disk1", 1024, {}});
    cards.push_back({"/dev/disk3", std::nullopt, {}, false});
  }
  return scenario == 2 ? 1 : 0;
}

int main()
{
  std::ostringstream escaped;
  jsonString(escaped, "quote\" slash\\ newline\n tab\t");
  if(escaped.str() != "\"quote\\\" slash\\\\ newline\\n tab\\t\"")
  {
    std::cerr << "JSON strings were not escaped correctly.\n";
    return 1;
  }
  try
  {
    std::ostringstream invalid;
    jsonString(invalid, std::string("\xc0\x80", 2));
    std::cerr << "Invalid UTF-8 was accepted as JSON.\n";
    return 1;
  }
  catch(const std::runtime_error&)
  {
  }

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
  output.str("");
  output.clear();

  scenario = 1;
  JsonStatus json;
  const int json_result = printSdCards("./sdFormat's", &json);
  const std::string json_output = output.str();
  std::cout.rdbuf(previous);

  if(empty_result != 0 || empty.find("No SD cards found") == std::string::npos ||
     empty.find("may not appear") == std::string::npos ||
     list_result != 0 || list.find("/dev/disk1") == std::string::npos ||
     list.find("/dev/disk2") == std::string::npos ||
     list.find("/dev/disk1") > list.find("/dev/disk2") ||
     list.find("PATH: /dev/disk2") == std::string::npos ||
     list.find("2048 bytes") == std::string::npos ||
     list.find("temporary 64 MiB file") == std::string::npos ||
     list.find("Multiple locations found; the test uses the first") == std::string::npos ||
     list.find("Size: unavailable") == std::string::npos ||
     list.find("Test: cannot identify the mounted card location") == std::string::npos ||
     error_result == 0 || !error_output.empty() ||
     json_result != 0 ||
     json_output.find("\"command\":\"list\",\"ok\":true") == std::string::npos ||
     json_output.find("\"device\":\"/dev/disk3\",\"size_bytes\":null") == std::string::npos ||
     json_output.find("\"mounted_volumes\":[\"/Volumes/Card 1\",\"/Volumes/Card 2\"]") == std::string::npos ||
     json_output.find("\"mounts_available\":false") == std::string::npos ||
     json_output.find("Identified SD cards:") != std::string::npos)
  {
    std::cerr << "Unexpected SD card listing output or error handling.\n";
    return 1;
  }
#ifdef _WIN32
  if(list.find("& './sdFormat''s' --test '/dev/disk2'") == std::string::npos ||
     list.find("& './sdFormat''s' --info '/dev/disk2'") == std::string::npos)
#else
  if(list.find("sudo './sdFormat'\\''s' --test /dev/disk2") == std::string::npos ||
     list.find("sudo './sdFormat'\\''s' --info /dev/disk2") == std::string::npos)
#endif
  {
    std::cerr << "Card commands were not quoted correctly.\n";
    return 1;
  }
  return 0;
}
