#pragma once

#include "dsmr_parser/util.h"
#include <array>
#include <cstdarg>
#include <cstdio>
#include <doctest.h>
#include <functional>
#include <ostream>
#include <string>
#include <vector>

class LogFixture {
public:
  LogFixture()
      : doctest_context_scope([this](std::ostream* out) {
          for (const auto& msg : messages) {
            *out << '\n' << msg;
          }
        }) {
    dsmr_parser::Logger::set_log_function([this](dsmr_parser::LogLevel level, const char* fmt, va_list args) {
      std::array<char, 2000> buffer{};
      std::vsnprintf(buffer.data(), buffer.size(), fmt, args);
      messages.push_back(std::string(level_prefix(level)) + buffer.data());
    });
  }

  ~LogFixture() {
    dsmr_parser::Logger::set_log_function([](dsmr_parser::LogLevel, const char*, va_list) {});
  }

  [[nodiscard]] bool contains(const std::string& substr) const {
    for (const auto& msg : messages) {
      if (msg.find(substr) != std::string::npos)
        return true;
    }
    return false;
  }

  void clear() { messages.clear(); }

  std::vector<std::string> messages;

private:
  doctest::detail::ContextScope<std::function<void(std::ostream*)>> doctest_context_scope;

  static const char* level_prefix(dsmr_parser::LogLevel level) {
    switch (level) {
    case dsmr_parser::LogLevel::VERY_VERBOSE:
      return "[VV]  ";
    case dsmr_parser::LogLevel::VERBOSE:
      return "[VRB] ";
    case dsmr_parser::LogLevel::DEBUG:
      return "[DBG] ";
    case dsmr_parser::LogLevel::INFO:
      return "[INF] ";
    case dsmr_parser::LogLevel::WARNING:
      return "[WRN] ";
    case dsmr_parser::LogLevel::ERROR:
      return "[ERR] ";
    }
    return "";
  }
};
