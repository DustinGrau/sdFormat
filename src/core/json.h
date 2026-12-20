// SPDX-License-Identifier: MIT
#pragma once

#include <iostream>
#include <optional>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

struct JsonStatus
{
  std::string code;
  std::string message;
  std::vector<std::string> warnings;
  std::optional<std::string> test_directory;
  std::optional<std::string> temporary_file;
  std::optional<bool> verification_passed;
  std::optional<bool> temporary_file_removed;
};

inline void jsonString(std::ostream& out, const std::string& value)
{
  static const char hex[] = "0123456789abcdef";
  for(std::size_t i = 0; i < value.size();)
  {
    const auto c = static_cast<unsigned char>(value[i]);
    std::size_t length = 0;
    if(c < 0x80) length = 1;
    else if(c >= 0xc2 && c <= 0xdf) length = 2;
    else if(c >= 0xe0 && c <= 0xef) length = 3;
    else if(c >= 0xf0 && c <= 0xf4) length = 4;
    if(length == 0 || length > value.size() - i)
      throw std::runtime_error("Cannot encode a non-UTF-8 string as JSON.");
    for(std::size_t j = 1; j < length; ++j)
    {
      const auto next = static_cast<unsigned char>(value[i + j]);
      if((next & 0xc0) != 0x80 ||
         (j == 1 && ((c == 0xe0 && next < 0xa0) || (c == 0xed && next >= 0xa0) ||
                     (c == 0xf0 && next < 0x90) || (c == 0xf4 && next >= 0x90))))
        throw std::runtime_error("Cannot encode a non-UTF-8 string as JSON.");
    }
    i += length;
  }
  out << '"';
  for(unsigned char c : value)
  {
    switch(c)
    {
      case '"': out << "\\\""; break;
      case '\\': out << "\\\\"; break;
      case '\b': out << "\\b"; break;
      case '\f': out << "\\f"; break;
      case '\n': out << "\\n"; break;
      case '\r': out << "\\r"; break;
      case '\t': out << "\\t"; break;
      default:
        if(c < 0x20)
          out << "\\u00" << hex[c >> 4] << hex[c & 15];
        else
          out << static_cast<char>(c);
    }
  }
  out << '"';
}

inline void jsonWarnings(std::ostream& out, const std::vector<std::string>& warnings)
{
  out << ",\"warnings\":[";
  for(std::size_t i = 0; i < warnings.size(); ++i)
  {
    if(i) out << ',';
    jsonString(out, warnings[i]);
  }
  out << ']';
}

inline void jsonError(JsonStatus* status, const char* code, const char* message)
{
  if(status)
  {
    status->code = code;
    status->message = message;
  }
}

inline void printJsonFailure(const char* command, const JsonStatus& status)
{
  std::ostringstream out;
  out << "{\"schema_version\":1,\"command\":";
  jsonString(out, command);
  out << ",\"ok\":false,\"error\":{\"code\":";
  jsonString(out, status.code.empty() ? "operation_failed" : status.code);
  out << ",\"message\":";
  jsonString(out, status.message.empty() ? "The operation failed; see standard error." : status.message);
  out << '}';
  if(status.test_directory)
  {
    out << ",\"test_directory\":";
    jsonString(out, *status.test_directory);
  }
  if(status.temporary_file)
  {
    out << ",\"temporary_file\":";
    jsonString(out, *status.temporary_file);
  }
  if(status.verification_passed)
    out << ",\"verification_passed\":" << (*status.verification_passed ? "true" : "false");
  if(status.temporary_file_removed)
    out << ",\"temporary_file_removed\":" << (*status.temporary_file_removed ? "true" : "false");
  jsonWarnings(out, status.warnings);
  out << "}\n";
  std::cout << out.str();
}
