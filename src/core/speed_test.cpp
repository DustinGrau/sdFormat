// SPDX-License-Identifier: MIT

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "speed_test.h"
#include "json.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <system_error>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

constexpr std::size_t chunk_size = 1024 * 1024;
constexpr std::size_t alignment = 65536;
constexpr std::size_t audio_block_size = 4096;
constexpr std::size_t audio_block_limit_ms = 23;
constexpr std::size_t audio_iterations = 4;

unsigned char* aligned_buffer(std::vector<unsigned char>& storage)
{
  const auto address = reinterpret_cast<std::uintptr_t>(storage.data());
  const auto offset = (alignment - address % alignment) % alignment;
  return storage.data() + offset;
}

struct AudioLatencyStats {
  std::vector<std::uint64_t> latencies_us;
  std::uint64_t total_reads = 0;
  std::uint64_t failed_reads = 0;
  std::uint64_t max_latency_us = 0;

  void record(std::uint64_t latency_us) {
    latencies_us.push_back(latency_us);
    total_reads++;
    if(latency_us > max_latency_us) max_latency_us = latency_us;
  }

  std::uint64_t percentile(unsigned p) const {
    if(latencies_us.empty()) return 0;
    std::vector<std::uint64_t> sorted = latencies_us;
    std::sort(sorted.begin(), sorted.end());
    const std::size_t idx = (sorted.size() * p) / 100;
    return sorted[idx < sorted.size() ? idx : sorted.size() - 1];
  }
};

void fill_pattern(unsigned char* buffer, std::uint64_t block)
{
  std::uint64_t state = block + 0x9E3779B97F4A7C15ULL;
  for(std::size_t i = 0; i < chunk_size; i += sizeof(state))
  {
    state ^= state << 13;
    state ^= state >> 7;
    state ^= state << 17;
    std::memcpy(buffer + i, &state, sizeof(state));
  }
}

#ifdef _WIN32
using FileHandle = HANDLE;
const FileHandle invalid_handle = INVALID_HANDLE_VALUE;

unsigned long process_id() { return GetCurrentProcessId(); }

FileHandle create_file(const std::filesystem::path& path)
{
  // Use CreateFileW with explicit Windows 7+ compatible flags
  return CreateFileW(path.c_str(), GENERIC_READ | GENERIC_WRITE, 0, nullptr,
                     CREATE_NEW, FILE_ATTRIBUTE_NORMAL | FILE_FLAG_NO_BUFFERING,
                     nullptr);
}

bool already_exists() { return GetLastError() == ERROR_FILE_EXISTS || GetLastError() == ERROR_ALREADY_EXISTS; }
void report_error(const char* operation)
{
  std::fprintf(stderr, "%s failed (Windows error %lu).\n", operation,
               static_cast<unsigned long>(GetLastError()));
}

bool write_block(FileHandle handle, const unsigned char* buffer)
{
  DWORD written = 0;
  if(!WriteFile(handle, buffer, static_cast<DWORD>(chunk_size), &written, nullptr))
  {
    report_error("Writing test file");
    return false;
  }
  if(written != chunk_size)
  {
    std::fputs("Writing test file returned a short write.\n", stderr);
    return false;
  }
  return true;
}

bool read_block(FileHandle handle, unsigned char* buffer)
{
  DWORD bytes_read = 0;
  if(!ReadFile(handle, buffer, static_cast<DWORD>(chunk_size), &bytes_read, nullptr))
  {
    report_error("Reading test file without caching");
    return false;
  }
  if(bytes_read != chunk_size)
  {
    std::fputs("Reading test file returned a short read.\n", stderr);
    return false;
  }
  return true;
}

bool sync_file(FileHandle handle)
{
  if(FlushFileBuffers(handle)) return true;
  report_error("Flushing test file");
  return false;
}

bool rewind_file(FileHandle handle)
{
  LARGE_INTEGER offset{};
  if(SetFilePointerEx(handle, offset, nullptr, FILE_BEGIN)) return true;
  report_error("Rewinding test file");
  return false;
}

bool close_file(FileHandle handle)
{
  if(CloseHandle(handle)) return true;
  report_error("Closing test file");
  return false;
}
#else
using FileHandle = int;
constexpr FileHandle invalid_handle = -1;

unsigned long process_id() { return static_cast<unsigned long>(getpid()); }

FileHandle create_file(const std::filesystem::path& path)
{
  int flags = O_CREAT | O_EXCL | O_RDWR;
#ifdef __linux__
  flags |= O_DIRECT;
#endif
  const int fd = ::open(path.c_str(), flags, 0600);
  return fd;
}

bool already_exists() { return errno == EEXIST; }
void report_error(const char* operation) { std::perror(operation); }

bool write_block(FileHandle handle, const unsigned char* buffer)
{
  ssize_t written;
  do { written = ::write(handle, buffer, chunk_size); } while(written == -1 && errno == EINTR);
  if(written == -1)
  {
    report_error("Writing test file without caching");
    return false;
  }
  if(static_cast<std::size_t>(written) != chunk_size)
  {
    std::fputs("Writing test file returned a short write.\n", stderr);
    return false;
  }
  return true;
}

bool read_block(FileHandle handle, unsigned char* buffer)
{
  ssize_t bytes_read;
  do { bytes_read = ::read(handle, buffer, chunk_size); } while(bytes_read == -1 && errno == EINTR);
  if(bytes_read == -1)
  {
    report_error("Reading test file without caching");
    return false;
  }
  if(static_cast<std::size_t>(bytes_read) != chunk_size)
  {
    std::fputs("Reading test file returned a short read.\n", stderr);
    return false;
  }
  return true;
}

bool sync_file(FileHandle handle)
{
  if(::fsync(handle) == 0) return true;
  report_error("Flushing test file");
  return false;
}

bool rewind_file(FileHandle handle)
{
  if(::lseek(handle, 0, SEEK_SET) != -1) return true;
  report_error("Rewinding test file");
  return false;
}

bool close_file(FileHandle handle)
{
  if(::close(handle) == 0) return true;
  report_error("Closing test file");
  return false;
}
#endif

#ifdef _WIN32
bool read_audio_block(FileHandle handle, unsigned char* buffer)
{
  DWORD bytes_read = 0;
  if(!ReadFile(handle, buffer, static_cast<DWORD>(audio_block_size), &bytes_read, nullptr))
  {
    return false;
  }
  if(bytes_read != audio_block_size)
  {
    return false;
  }
  return true;
}
#else
bool read_audio_block(FileHandle handle, unsigned char* buffer)
{
  ssize_t bytes_read;
  do { bytes_read = ::read(handle, buffer, audio_block_size); } while(bytes_read == -1 && errno == EINTR);
  if(bytes_read == -1 || static_cast<std::size_t>(bytes_read) != audio_block_size)
  {
    return false;
  }
  return true;
}
#endif

bool run_audio_latency_test(FileHandle handle, AudioLatencyStats& stats)
{
  std::vector<unsigned char> buffer_storage(audio_block_size + alignment);
  unsigned char* const buffer = aligned_buffer(buffer_storage);

  stats.total_reads = 0;
  stats.failed_reads = 0;
  stats.max_latency_us = 0;
  stats.latencies_us.clear();

  if(!rewind_file(handle)) return false;

  for(std::size_t iteration = 0; iteration < audio_iterations; ++iteration)
  {
    if(!rewind_file(handle)) return false;

    while(true)
    {
      const auto start = std::chrono::high_resolution_clock::now();
      const bool success = read_audio_block(handle, buffer);
      const auto end = std::chrono::high_resolution_clock::now();

      if(!success) break;

      const auto latency_us = std::chrono::duration_cast<std::chrono::microseconds>(
        end - start).count();
      stats.record(latency_us);
    }
  }

  return stats.total_reads > 0;
}

} // namespace

int runSpeedTest(const char* directory, std::uint64_t size_bytes, const char* display_path,
                 JsonStatus* json)
{
  if(size_bytes == 0 || size_bytes % chunk_size != 0)
  {
    jsonError(json, "invalid_test_size", "Test size must be a positive multiple of 1 MiB.");
    std::fputs("Error: Test size must be a positive multiple of 1 MiB.\n", stderr);
    return 1;
  }

  std::error_code error;
  const std::filesystem::path dir(directory);
  if(!std::filesystem::is_directory(dir, error))
  {
    jsonError(json, "test_target_inaccessible", "Cannot access the test location; see standard error.");
    std::fprintf(stderr, "Error: Cannot access the test location: %s%s%s\n",
                 directory, error ? ": " : "", error ? error.message().c_str() : "");
    return 1;
  }

  const std::uint64_t blocks = size_bytes / chunk_size;
  if(json) json->test_directory = directory;
  else
    std::cout << "Testing " << (display_path ? display_path : directory)
              << " with " << blocks << " MiB (uncached I/O requested).\n" << std::flush;

  std::vector<unsigned char> expected_storage(chunk_size + alignment);
  std::vector<unsigned char> actual_storage(chunk_size + alignment);
  unsigned char* const expected = aligned_buffer(expected_storage);
  unsigned char* const actual = aligned_buffer(actual_storage);
  const auto nonce = std::chrono::steady_clock::now().time_since_epoch().count();
  std::filesystem::path path;
  FileHandle handle = invalid_handle;
  for(unsigned attempt = 0; attempt < 128; ++attempt)
  {
    path = dir / (".sdformat-speed-test-" + std::to_string(process_id()) + "-" +
                  std::to_string(nonce) + "-" + std::to_string(attempt));
    handle = create_file(path);
    if(handle != invalid_handle) break;
    if(!already_exists())
    {
      jsonError(json, "test_file_create_failed", "Unable to create the test file; see standard error.");
      report_error("Creating uncached test file");
      return 1;
    }
  }
  if(handle == invalid_handle)
  {
    jsonError(json, "test_file_create_failed", "Could not create a unique test file.");
    std::fputs("Error: Could not create a unique test file.\n", stderr);
    return 1;
  }

  if(json) json->temporary_file = path.string();
  else std::cout << "Temporary file: " << path.string() << '\n' << std::flush;
  bool ok = true;
#ifdef __APPLE__
  if(::fcntl(handle, F_NOCACHE, 1) == -1)
  {
    report_error("Disabling test file caching");
    jsonError(json, "uncached_io_failed", "Unable to disable test file caching; see standard error.");
    ok = false;
  }
#endif

  std::chrono::steady_clock::duration write_time{};
  std::chrono::steady_clock::duration read_time{};
  const std::uint64_t progress_interval = (blocks + 3) / 4;
  auto last_progress = std::chrono::steady_clock::now();
  const auto report_progress = [&](const char* label, std::uint64_t completed) {
    if(json) return;
    const auto now = std::chrono::steady_clock::now();
    if(completed == blocks || completed % progress_interval == 0 ||
       now - last_progress >= std::chrono::seconds(2))
    {
      std::cout << label << completed << "/" << blocks << " MiB\n" << std::flush;
      last_progress = now;
    }
  };
  if(ok && !json)
    std::cout << "Writing test data...\n" << std::flush;
  for(std::uint64_t block = 0; ok && block < blocks; ++block)
  {
    fill_pattern(expected, block);
    const auto start = std::chrono::steady_clock::now();
    ok = write_block(handle, expected);
    if(!ok) jsonError(json, "test_write_failed", "Writing the test file failed; see standard error.");
    write_time += std::chrono::steady_clock::now() - start;
    if(ok) report_progress("Written: ", block + 1);
  }
  if(ok)
  {
    if(!json) std::cout << "Flushing test data...\n" << std::flush;
    const auto start = std::chrono::steady_clock::now();
    ok = sync_file(handle);
    if(!ok) jsonError(json, "test_flush_failed", "Flushing the test file failed; see standard error.");
    write_time += std::chrono::steady_clock::now() - start;
  }

  if(ok)
  {
    if(!json) std::cout << "Reading and verifying test data...\n" << std::flush;
    ok = rewind_file(handle);
    if(!ok) jsonError(json, "test_rewind_failed", "Rewinding the test file failed; see standard error.");
    last_progress = std::chrono::steady_clock::now();
  }
  for(std::uint64_t block = 0; ok && block < blocks; ++block)
  {
    const auto start = std::chrono::steady_clock::now();
    ok = read_block(handle, actual);
    if(!ok) jsonError(json, "test_read_failed", "Reading the test file failed; see standard error.");
    read_time += std::chrono::steady_clock::now() - start;
    if(!ok) break;
    fill_pattern(expected, block);
    if(std::memcmp(expected, actual, chunk_size) != 0)
    {
      std::fprintf(stderr, "Error: Test data verification failed in block %llu.\n",
                   static_cast<unsigned long long>(block));
      jsonError(json, "verification_failed", "Test data verification failed.");
      if(json) json->verification_passed = false;
      ok = false;
    }
    if(ok) report_progress("Read and verified: ", block + 1);
  }
  if(ok && json) json->verification_passed = true;

  AudioLatencyStats audio_stats;
  if(ok)
  {
    if(!json) std::cout << "Testing audio block-read latency (4KB blocks, 4 iterations)...\n" << std::flush;
    if(!run_audio_latency_test(handle, audio_stats))
    {
      std::fprintf(stderr, "Error: Audio latency test failed.\n");
      jsonError(json, "audio_test_failed", "Audio latency test failed; see standard error.");
      ok = false;
    }
  }

  if(!close_file(handle))
  {
    if(ok) jsonError(json, "test_file_close_failed", "Closing the test file failed; see standard error.");
    else if(json) json->warnings.push_back("Closing the test file also failed; see standard error.");
    ok = false;
  }
  if(!json) std::cout << "Removing temporary file...\n" << std::flush;
  
  // Use native Windows API for file removal to avoid STL issues with Windows version macros
  #ifdef _WIN32
  if(!DeleteFileW(path.c_str()))
  {
    const DWORD err = GetLastError();
    if(err != ERROR_FILE_NOT_FOUND)
    {
      std::fprintf(stderr, "Error: Could not remove test file '%s' (Windows error %lu).\n",
                   path.string().c_str(), err);
      if(json)
      {
        json->temporary_file_removed = false;
        if(ok) jsonError(json, "test_file_cleanup_failed", "Could not remove the test file; see standard error.");
        else json->warnings.push_back("Could not remove the test file; see standard error.");
      }
      ok = false;
    }
  }
  else if(json) json->temporary_file_removed = true;
  #else
  if(!std::filesystem::remove(path, error))
  {
    std::fprintf(stderr, "Error: Could not remove test file '%s'%s%s.\n",
                 path.string().c_str(), error ? ": " : "",
                 error ? error.message().c_str() : "");
    if(json)
    {
      json->temporary_file_removed = false;
      if(ok) jsonError(json, "test_file_cleanup_failed", "Could not remove the test file; see standard error.");
      else json->warnings.push_back("Could not remove the test file; see standard error.");
    }
    ok = false;
  }
  else if(json) json->temporary_file_removed = true;
  #endif
  if(!ok) return 1;

  const double write_seconds = std::chrono::duration<double>(write_time).count();
  const double read_seconds = std::chrono::duration<double>(read_time).count();
  if(write_seconds <= 0 || read_seconds <= 0)
  {
    jsonError(json, "timing_failed", "Unable to measure elapsed time.");
    std::fputs("Error: Unable to measure elapsed time.\n", stderr);
    return 1;
  }
  const double mib = static_cast<double>(size_bytes) / chunk_size;
  if(json)
  {
    std::ostringstream out;
    out << "{\"schema_version\":1,\"command\":\"test\",\"ok\":true,\"device\":";
    jsonString(out, display_path ? display_path : directory);
    out << ",\"test_directory\":";
    jsonString(out, directory);
    out << ",\"bytes_tested\":" << size_bytes
        << ",\"write_mib_per_second\":" << std::setprecision(17) << mib / write_seconds
        << ",\"read_mib_per_second\":" << mib / read_seconds
        << ",\"verification_passed\":true,\"temporary_file_removed\":true";
    if(audio_stats.total_reads > 0)
    {
      out << ",\"audio_latency_test\":{\"total_reads\":" << audio_stats.total_reads
          << ",\"min_latency_us\":" << (audio_stats.latencies_us.empty() ? 0 : *std::min_element(audio_stats.latencies_us.begin(), audio_stats.latencies_us.end()))
          << ",\"p50_latency_us\":" << audio_stats.percentile(50)
          << ",\"p95_latency_us\":" << audio_stats.percentile(95)
          << ",\"p99_latency_us\":" << audio_stats.percentile(99)
          << ",\"max_latency_us\":" << audio_stats.max_latency_us
          << ",\"max_acceptable_us\":" << (audio_block_limit_ms * 1000)
          << ",\"suitable_for_audio\":" << (audio_stats.max_latency_us <= audio_block_limit_ms * 1000 ? "true" : "false") << "}";
    }
    jsonWarnings(out, json->warnings);
    out << "}\n";
    std::cout << out.str();
    return 0;
  }
  std::cout << std::fixed << std::setprecision(2)
            << "Write speed (including flush): " << mib / write_seconds << " MiB/s\n"
            << "Read speed (excluding verification): " << mib / read_seconds << " MiB/s\n"
            << "Data verification passed. Test file removed.\n";
  if(audio_stats.total_reads > 0)
  {
    std::cout << std::scientific << std::setprecision(1) 
              << "\nAudio block-read latency (4KB blocks, " << audio_iterations << " iterations):\n"
              << "  Minimum: " << audio_stats.percentile(0) << " µs\n"
              << "  P50: " << audio_stats.percentile(50) << " µs\n"
              << "  P95: " << audio_stats.percentile(95) << " µs\n"
              << "  P99: " << audio_stats.percentile(99) << " µs\n"
              << "  Maximum: " << audio_stats.max_latency_us << " µs\n"
              << "  Limit: " << (audio_block_limit_ms * 1000) << " µs (23 ms for glitch-free playback)\n"
              << "  Verdict: ";
    if(audio_stats.max_latency_us <= audio_block_limit_ms * 1000)
    {
      std::cout << "✓ PASS - Card is suitable for polyphonic audio playback\n";
    }
    else if(audio_stats.max_latency_us <= audio_block_limit_ms * 1000 * 1.5)
    {
      std::cout << "⚠ CAUTION - Card approaching glitch threshold (" << audio_stats.max_latency_us / 1000.0 << " ms max)\n";
    }
    else
    {
      std::cout << "✗ FAIL - Card will cause audio glitches (" << audio_stats.max_latency_us / 1000.0 << " ms max > 23 ms limit)\n";
    }
  }
  return 0;
}
