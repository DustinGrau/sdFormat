// SPDX-License-Identifier: MIT
#pragma once

#include <filesystem>
#include <vector>

#include "card_list.h"

int findSdCardsLinux(const std::filesystem::path& block_devices,
                     const std::filesystem::path& mount_table,
                     std::vector<SdCard>& cards);
