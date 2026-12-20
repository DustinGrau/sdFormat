#include <chrono>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>
#include <system_error>

#include "speed_test.h"
#include "json.h"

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
  JsonStatus cleanup_failure;
  jsonError(&cleanup_failure, "test_file_cleanup_failed", "Could not remove the test file.");
  cleanup_failure.test_directory = "/card";
  cleanup_failure.temporary_file = "/card/test-file";
  cleanup_failure.verification_passed = true;
  cleanup_failure.temporary_file_removed = false;
  std::ostringstream failure_report;
  std::streambuf* previous_output = std::cout.rdbuf(failure_report.rdbuf());
  printJsonFailure("test", cleanup_failure);
  std::cout.rdbuf(previous_output);
  if(failure_report.str().find("\"code\":\"test_file_cleanup_failed\"") == std::string::npos ||
     failure_report.str().find("\"temporary_file\":\"/card/test-file\"") == std::string::npos ||
     failure_report.str().find("\"temporary_file_removed\":false") == std::string::npos)
  {
    std::cerr << "Cleanup failure details were not reported.\n";
    return 1;
  }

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
  previous_output = std::cout.rdbuf(report.rdbuf());
  const int result = runSpeedTest(dir.string().c_str(), 2ULL * 1024 * 1024, "card-path");
  const std::string output = report.str();
  report.str("");
  report.clear();
  JsonStatus json;
  const int json_result = runSpeedTest(dir.string().c_str(), 2ULL * 1024 * 1024, "card-path", &json);
  const std::string json_output = report.str();
  std::cout.rdbuf(previous_output);

  std::ifstream sentinel_file(sentinel);
  std::string contents;
  sentinel_file >> contents;
  sentinel_file.close();
  bool only_sentinel = true;
  for(const auto& entry : std::filesystem::directory_iterator(dir))
    if(entry.path() != sentinel) only_sentinel = false;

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
                     output.find("Data verification passed. Test file removed.") != std::string::npos &&
                     json_result == 0 &&
                     json_output.find("\"command\":\"test\",\"ok\":true") != std::string::npos &&
                     json_output.find("\"bytes_tested\":2097152") != std::string::npos &&
                     json_output.find("\"verification_passed\":true,\"temporary_file_removed\":true") != std::string::npos &&
                     json_output.find("Writing test data") == std::string::npos &&
                     json.temporary_file_removed && *json.temporary_file_removed;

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
