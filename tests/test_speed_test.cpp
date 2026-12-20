#include <chrono>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>

#include "speed_test.h"

static bool appearsInOrder(const std::string& text, std::initializer_list<const char*> messages)
{
  std::size_t position = 0;
  for(const char* message : messages)
  {
    position = text.find(message, position);
    if(position == std::string::npos) return false;
    ++position;
  }
  return true;
}

int main()
{
  if(runSpeedTest(".", 0) == 0 || runSpeedTest(".", 1024) == 0)
  {
    std::cerr << "Invalid test size was accepted.\n";
    return 1;
  }

  const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
  const auto dir = std::filesystem::temp_directory_path() /
                   ("sdformat-speed-test-case-" + std::to_string(nonce));
  std::error_code error;
  if(!std::filesystem::create_directory(dir, error))
  {
    std::cerr << "Could not create test directory: " << error.message() << '\n';
    return 1;
  }

  const auto sentinel = dir / "existing-file";
  {
    std::ofstream file(sentinel);
    file << "preserve";
    if(!file)
    {
      std::cerr << "Could not create sentinel file.\n";
      return 1;
    }
  }

  if(runSpeedTest(sentinel.string().c_str(), 1024 * 1024) == 0)
  {
    std::cerr << "A file was accepted as the target directory.\n";
    return 1;
  }

  std::ostringstream report;
  std::streambuf* previous_output = std::cout.rdbuf(report.rdbuf());
  const int result = runSpeedTest(dir.string().c_str(), 2ULL * 1024 * 1024, "card-path");
  std::cout.rdbuf(previous_output);

  std::ifstream sentinel_file(sentinel);
  std::string contents;
  sentinel_file >> contents;
  sentinel_file.close();
  bool only_sentinel = true;
  for(const auto& entry : std::filesystem::directory_iterator(dir))
    if(entry.path() != sentinel) only_sentinel = false;

  const std::string output = report.str();
  const bool valid = result == 0 && contents == "preserve" && only_sentinel &&
                     appearsInOrder(output, {
                       "Testing card-path with 2 MiB",
                       "Temporary file:",
                       "Writing test data...",
                       "Written: 1/2 MiB",
                       "Written: 2/2 MiB",
                       "Flushing test data...",
                       "Reading and verifying test data...",
                       "Read and verified: 1/2 MiB",
                       "Read and verified: 2/2 MiB",
                       "Removing temporary file..."
                     }) &&
                     output.find("Write speed (including flush):") != std::string::npos &&
                     output.find("Read speed (excluding verification):") != std::string::npos &&
                     output.find("Data verification passed. Test file removed.") != std::string::npos;

  std::filesystem::remove(sentinel, error);
  if(error)
  {
    std::cerr << "Could not remove sentinel: " << error.message() << '\n';
    return 1;
  }
  if(!std::filesystem::remove(dir, error) || error)
  {
    std::cerr << "Could not remove test directory: " << error.message() << '\n';
    return 1;
  }
  if(!valid)
  {
    std::cerr << "Unexpected speed test result:\n" << output;
    return 1;
  }
  return 0;
}
