#pragma once

#include <string>

namespace sdformat {

bool is_root();
bool require_root(const std::string& reason = "");

} // namespace sdformat
