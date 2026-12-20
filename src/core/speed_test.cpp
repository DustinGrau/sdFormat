// SPDX-License-Identifier: MIT

#if defined(__linux__) && !defined(_GNU_SOURCE)
#define _GNU_SOURCE
#endif

#include "speed_test.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <iomanip>
#include <iostream>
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

unsigned char* aligned_buffer(std::vector<unsigned char>& storage)
{
  const auto address = reinterpret_cast<std::uintptr_t>(storage.data());
  const auto offset = (alignment - address % alignment) % alignment;
  return storage.data() + offset;
}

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

} // namespace

int runSpeedTest(const char* directory, std::uint64_t size_bytes, const char* display_path)
{
  if(size_bytes == 0 || size_bytes % chunk_size != 0)
  {
    std::fputs("Error: Test size must be a positive multiple of 1 MiB.\n", stderr);
    return 1;
  }

  std::error_code error;
  const std::filesystem::path dir(directory);
  if(!std::filesystem::is_directory(dir, error))
  {
    std::fprintf(stderr, "Error: Cannot access the test location: %s%s%s\n",
                 directory, error ? ": " : "", error ? error.message().c_str() : "");
    return 1;
  }

  const std::uint64_t blocks = size_bytes / chunk_size;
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
      report_error("Creating uncached test file");
      return 1;
    }
  }
  if(handle == invalid_handle)
  {
    std::fputs("Error: Could not create a unique test file.\n", stderr);
    return 1;
  }

  std::cout << "Temporary file: " << path.string() << '\n' << std::flush;
  bool ok = true;
#ifdef __APPLE__
  if(::fcntl(handle, F_NOCACHE, 1) == -1)
  {
    report_error("Disabling test file caching");
    ok = false;
  }
#endif

  std::chrono::steady_clock::duration write_time{};
  std::chrono::steady_clock::duration read_time{};
  const std::uint64_t progress_interval = (blocks + 3) / 4;
  auto last_progress = std::chrono::steady_clock::now();
  const auto report_progress = [&](const char* label, std::uint64_t completed) {
    const auto now = std::chrono::steady_clock::now();
    if(completed == blocks || completed % progress_interval == 0 ||
       now - last_progress >= std::chrono::seconds(2))
    {
      std::cout << label << completed << "/" << blocks << " MiB\n" << std::flush;
      last_progress = now;
    }
  };
  if(ok)
    std::cout << "Writing test data...\n" << std::flush;
  for(std::uint64_t block = 0; ok && block < blocks; ++block)
  {
    fill_pattern(expected, block);
    const auto start = std::chrono::steady_clock::now();
    ok = write_block(handle, expected);
    write_time += std::chrono::steady_clock::now() - start;
    if(ok) report_progress("Written: ", block + 1);
  }
  if(ok)
  {
    std::cout << "Flushing test data...\n" << std::flush;
    const auto start = std::chrono::steady_clock::now();
    ok = sync_file(handle);
    write_time += std::chrono::steady_clock::now() - start;
  }

  if(ok)
  {
    std::cout << "Reading and verifying test data...\n" << std::flush;
    ok = rewind_file(handle);
    last_progress = std::chrono::steady_clock::now();
  }
  for(std::uint64_t block = 0; ok && block < blocks; ++block)
  {
    const auto start = std::chrono::steady_clock::now();
    ok = read_block(handle, actual);
    read_time += std::chrono::steady_clock::now() - start;
    if(!ok) break;
    fill_pattern(expected, block);
    if(std::memcmp(expected, actual, chunk_size) != 0)
    {
      std::fprintf(stderr, "Error: Test data verification failed in block %llu.\n",
                   static_cast<unsigned long long>(block));
      ok = false;
    }
    if(ok) report_progress("Read and verified: ", block + 1);
  }
  if(!close_file(handle)) ok = false;
  std::cout << "Removing temporary file...\n" << std::flush;
  if(!std::filesystem::remove(path, error))
  {
    std::fprintf(stderr, "Error: Could not remove test file '%s'%s%s.\n",
                 path.string().c_str(), error ? ": " : "",
                 error ? error.message().c_str() : "");
    ok = false;
  }
  if(!ok) return 1;

  const double write_seconds = std::chrono::duration<double>(write_time).count();
  const double read_seconds = std::chrono::duration<double>(read_time).count();
  if(write_seconds <= 0 || read_seconds <= 0)
  {
    std::fputs("Error: Unable to measure elapsed time.\n", stderr);
    return 1;
  }
  const double mib = static_cast<double>(size_bytes) / chunk_size;
  std::cout << std::fixed << std::setprecision(2)
            << "Write speed (including flush): " << mib / write_seconds << " MiB/s\n"
            << "Read speed (excluding verification): " << mib / read_seconds << " MiB/s\n"
            << "Data verification passed. Test file removed.\n";
  return 0;
}
