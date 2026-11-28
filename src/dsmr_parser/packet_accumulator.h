#pragma once
#include "util.h"
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

namespace dsmr_parser {

// Receives unencrypted DSMR packets.
class PacketAccumulator final {
  enum class State : uint8_t { WaitingForPacketStartSymbol, WaitingForPacketEndSymbol, WaitingForCrcAndCRLF };
  std::span<uint8_t> _buffer;
  std::size_t _size = 0;
  State _state = State::WaitingForPacketStartSymbol;
  bool _check_crc;

public:
  PacketAccumulator(std::span<uint8_t> buffer, bool check_crc) : _buffer(buffer), _check_crc(check_crc) {}

  // Returns a view into the buffer on the LF that completes a valid footer.
  std::optional<DsmrUnencryptedTelegram> process_byte(const uint8_t byte) {
    if (byte == '/') {
      Logger::log(LogLevel::VERBOSE, "Found telegram start symbol '/'");
      _size = 0;
      _state = State::WaitingForPacketEndSymbol;
    } else if (_state == State::WaitingForPacketStartSymbol) {
      return std::nullopt;
    }

    if (_size == _buffer.size()) {
      Logger::log(LogLevel::DEBUG, "Buffer overflow. Discarding the accumulated data");
      _state = State::WaitingForPacketStartSymbol;
      return std::nullopt;
    }
    _buffer[_size++] = byte;

    if (_state == State::WaitingForPacketEndSymbol && byte == '!') {
      Logger::log(LogLevel::VERBOSE, "Found telegram end symbol '!'");
      _state = State::WaitingForCrcAndCRLF;
    } else if (_state == State::WaitingForCrcAndCRLF && byte == '\n') {
      _state = State::WaitingForPacketStartSymbol;
      const std::string_view packet(reinterpret_cast<const char*>(_buffer.data()), _size);
      const auto telegram = DsmrUnencryptedTelegram::from_bytes(packet, _check_crc);
      if (telegram) {
        Logger::log(LogLevel::VERBOSE, "Successfully received the telegram %s", _check_crc ? "with correct CRC" : "without CRC check");
      }
      return telegram;
    }
    return std::nullopt;
  }
};

}
