// SPDX-License-Identifier: MIT

#include <CoreFoundation/CoreFoundation.h>
#include <DiskArbitration/DiskArbitration.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/storage/IOMedia.h>

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <limits.h>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "card_list.h"

namespace {

bool isTrue(CFDictionaryRef description, CFStringRef key)
{
  return CFDictionaryGetValue(description, key) == kCFBooleanTrue;
}

bool isSdProtocol(CFDictionaryRef description)
{
  CFTypeRef protocol = CFDictionaryGetValue(description, kDADiskDescriptionDeviceProtocolKey);
  return protocol != nullptr && CFGetTypeID(protocol) == CFStringGetTypeID() &&
         CFEqual(protocol, CFSTR("Secure Digital"));
}

} // namespace

int findSdCards(std::vector<SdCard>& cards)
{
  DASessionRef session = DASessionCreate(kCFAllocatorDefault);
  if(session == nullptr)
  {
    std::fputs("Unable to connect to Disk Arbitration.\n", stderr);
    return 1;
  }

  io_iterator_t iterator = IO_OBJECT_NULL;
  const kern_return_t result = IOServiceGetMatchingServices(
      kIOMainPortDefault, IOServiceMatching(kIOMediaClass), &iterator);
  if(result != KERN_SUCCESS)
  {
    std::fprintf(stderr, "Unable to enumerate disks (error %d).\n", result);
    CFRelease(session);
    return 1;
  }

  std::vector<std::tuple<std::string, std::uint64_t, std::string, bool>> mounts;
  bool failed = false;
  bool mount_warning = false;
  io_service_t media;
  while((media = IOIteratorNext(iterator)) != IO_OBJECT_NULL)
  {
    std::uint64_t registry_id = 0;
    const bool has_registry_id = IORegistryEntryGetRegistryEntryID(media, &registry_id) == KERN_SUCCESS;
    DADiskRef disk = DADiskCreateFromIOMedia(kCFAllocatorDefault, session, media);
    IOObjectRelease(media);
    if(disk == nullptr)
    {
      mount_warning = true;
      continue;
    }
    const char* name = DADiskGetBSDName(disk);
    if(name == nullptr)
    {
      mount_warning = true;
      CFRelease(disk);
      continue;
    }
    CFDictionaryRef description = DADiskCopyDescription(disk);
    if(description == nullptr)
    {
      mount_warning = true;
      std::fprintf(stderr, "Warning: unable to inspect disk %s.\n", name);
      CFRelease(disk);
      continue;
    }

    if(isTrue(description, kDADiskDescriptionMediaWholeKey) &&
       isTrue(description, kDADiskDescriptionMediaRemovableKey) &&
       isSdProtocol(description))
    {
      CFTypeRef size = CFDictionaryGetValue(description, kDADiskDescriptionMediaSizeKey);
      std::int64_t bytes = 0;
      if(size == nullptr || CFGetTypeID(size) != CFNumberGetTypeID() ||
         !CFNumberGetValue(static_cast<CFNumberRef>(size), kCFNumberSInt64Type, &bytes) ||
         bytes <= 0)
      {
        std::fprintf(stderr, "Warning: unable to determine the size of /dev/%s.\n", name);
        cards.push_back({std::string("/dev/") + name, std::nullopt, {}});
      }
      else
        cards.push_back({std::string("/dev/") + name, static_cast<std::uint64_t>(bytes), {}});
      if(has_registry_id)
        cards.back().media_id = std::to_string(registry_id);
    }

    CFTypeRef path = CFDictionaryGetValue(description, kDADiskDescriptionVolumePathKey);
    if(path != nullptr && CFGetTypeID(path) == CFURLGetTypeID())
    {
      DADiskRef whole = DADiskCopyWholeDisk(disk);
      char mount[PATH_MAX];
      if(whole == nullptr || DADiskGetBSDName(whole) == nullptr ||
         !CFURLGetFileSystemRepresentation(static_cast<CFURLRef>(path), true,
                                           reinterpret_cast<UInt8*>(mount), sizeof(mount)))
        mount_warning = true;
      else
      {
        const std::string whole_name = DADiskGetBSDName(whole);
        const std::string partition_name = name;
        std::uint64_t partition = 0;
        bool known = partition_name == whole_name;
        const std::string prefix = whole_name + "s";
        if(!known && partition_name.rfind(prefix, 0) == 0)
        {
          const char* first = partition_name.data() + prefix.size();
          const char* last = partition_name.data() + partition_name.size();
          const auto parsed = std::from_chars(first, last, partition);
          known = parsed.ec == std::errc{} && parsed.ptr != first;
        }
        mounts.emplace_back("/dev/" + whole_name, partition, mount, known);
      }
      if(whole != nullptr)
        CFRelease(whole);
    }
    CFRelease(description);
    CFRelease(disk);
    if(failed)
      break;
  }
  if(!IOIteratorIsValid(iterator))
  {
    std::fputs("Disk enumeration changed; please retry.\n", stderr);
    failed = true;
  }
  IOObjectRelease(iterator);
  CFRelease(session);
  if(failed)
    return 1;
  if(mount_warning)
  {
    std::fputs("Warning: some mounted volumes could not be identified.\n", stderr);
    for(SdCard& card : cards)
      card.mounts_available = false;
  }

  std::sort(mounts.begin(), mounts.end());
  for(SdCard& card : cards)
    for(const auto& mount : mounts)
      if(std::get<0>(mount) == card.device)
      {
        if(!std::get<3>(mount))
        {
          std::fprintf(stderr, "Warning: unable to identify the order of locations for %s.\n",
                       card.device.c_str());
          card.mounts_available = false;
        }
        else
          card.mounted_volumes.push_back(std::get<2>(mount));
      }
  return 0;
}
