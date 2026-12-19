#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace sdformat {

struct Device {
  std::string path;
  std::string name;
  std::uint64_t size_bytes = 0;
  std::uint32_t sector_size = 512;
  bool removable = false;
};

class BlockDevice {
public:
  virtual ~BlockDevice() = default;
  virtual std::vector<Device> enumerate() = 0;
  virtual bool open(const Device& dev) = 0;
  virtual bool read(std::uint64_t lba, std::uint32_t count, std::uint8_t* buf) = 0;
  virtual bool write(std::uint64_t lba, std::uint32_t count, const std::uint8_t* buf) = 0;
  virtual bool flush() = 0;
  virtual void close() = 0;
};

std::unique_ptr<BlockDevice> create_blockdevice();

} // namespace sdformat
