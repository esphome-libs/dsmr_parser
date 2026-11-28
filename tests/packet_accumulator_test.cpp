#include "dsmr_parser/packet_accumulator.h"
#include "test_util.h"
#include <array>
#include <doctest.h>
#include <ostream>
#include <string>
#include <string_view>
#include <vector>

using namespace dsmr_parser;

namespace {

std::vector<std::string> receive_packets(PacketAccumulator& accumulator, std::string_view bytes) {
  std::vector<std::string> packets;
  for (const char byte : bytes) {
    if (const auto telegram = accumulator.process_byte(static_cast<uint8_t>(byte))) {
      packets.emplace_back(telegram->full_content());
    }
  }
  return packets;
}

} // namespace

TEST_CASE_FIXTURE(LogFixture, "Packet with correct CRC completes on the final LF") {
  constexpr std::string_view msg = "/KFM5KAIFA-METER\r\n"
                                   "\r\n"
                                   "1-0:1.8.1(000671.578*kWh)\r\n"
                                   "1-0:1.7.0(00.318*kW)\r\n"
                                   "!1e1D\r\n";
  std::array<uint8_t, msg.size()> buffer;
  PacketAccumulator accumulator(buffer, true);

  CHECK(receive_packets(accumulator, msg.substr(0, msg.size() - 1)).empty());
  const auto telegram = accumulator.process_byte('\n');
  REQUIRE(telegram);
  CHECK(telegram->full_content() == msg);
  CHECK(contains("Found telegram start symbol '/'"));
  CHECK(contains("Found telegram end symbol '!'"));
  CHECK(contains("Successfully received the telegram with correct CRC"));
  CHECK(receive_packets(accumulator, "\r\n").empty());
  CHECK_FALSE(contains("Buffer overflow"));
}

TEST_CASE_FIXTURE(LogFixture, "Packet with incorrect CRC") {
  std::array<uint8_t, 32> buffer;
  PacketAccumulator accumulator(buffer, true);
  CHECK(receive_packets(accumulator, "/some data!0000\r\n").empty());
  CHECK(contains("CRC mismatch"));
}

TEST_CASE_FIXTURE(LogFixture, "Packet with incorrect CRC symbol") {
  std::array<uint8_t, 32> buffer;
  PacketAccumulator accumulator(buffer, true);
  CHECK(receive_packets(accumulator, "/some data!G000\r\n").empty());
  CHECK(contains("Incorrect CRC character 'G'"));
}

TEST_CASE_FIXTURE(LogFixture, "Packet without CRC completes on the final LF") {
  std::array<uint8_t, 32> buffer;
  PacketAccumulator accumulator(buffer, false);

  CHECK(receive_packets(accumulator, "/some data!\r").empty());
  const auto telegram = accumulator.process_byte('\n');
  REQUIRE(telegram);
  CHECK(telegram->full_content() == "/some data!\r\n");
  CHECK(telegram->content_without_crc() == "/some data!");
  CHECK(contains("Successfully received the telegram without CRC check"));
}

TEST_CASE_FIXTURE(LogFixture, "CRC checking accepts consecutive valid packets and skips noise and invalid packets") {
  std::array<uint8_t, 15> buffer;
  PacketAccumulator accumulator(buffer, true);
  const auto stream = "garbage /some !a3D4\r\n"
                      "garbage /some !a3D3\r\n"    // CRC mismatch
                      "garbage /so/some !a3D4\r\n" // Restart in the body
                      "/some !\r\n"                // Missing CRC
                      "/some !a3G4\r\n"            // Non-hex CRC
                      "/garbage garbage garbage"   // Buffer overflow
                      "/some !A3D4\r\n"
                      "/some !a3d4\r\n";

  const std::vector<std::string> expected{"/some !a3D4\r\n", "/some !a3D4\r\n", "/some !A3D4\r\n", "/some !a3d4\r\n"};
  CHECK(receive_packets(accumulator, stream) == expected);
}

TEST_CASE_FIXTURE(LogFixture, "Packets with and without CRC can alternate when CRC checking is disabled") {
  std::array<uint8_t, 15> buffer;
  PacketAccumulator accumulator(buffer, false);
  const auto stream = "garbage /some !\r\n"
                      "/partial/other !\r\n"
                      "/some !0000\r\n" // Unchecked CRC
                      "/garbage garbage garbage"
                      "/last !\r\n";

  const std::vector<std::string> expected{"/some !\r\n", "/other !\r\n", "/some !0000\r\n", "/last !\r\n"};
  CHECK(receive_packets(accumulator, stream) == expected);
}

TEST_CASE_FIXTURE(LogFixture, "Only garbage data produces no packet") {
  std::array<uint8_t, 16> buffer;
  PacketAccumulator accumulator(buffer, true);
  CHECK(receive_packets(accumulator, "garbage !a3D4\r\n!\r\n").empty());
}

TEST_CASE_FIXTURE(LogFixture, "A new start symbol restarts an unfinished body, CRC or CRLF") {
  std::array<uint8_t, 32> buffer;
  const std::vector<std::string> expected{"/some !a3D4\r\n"};
  for (const bool check_crc : {false, true}) {
    CAPTURE(check_crc);
    PacketAccumulator accumulator(buffer, check_crc);
    for (const auto prefix : {"/partial", "/some !", "/some !a3", "/some !a3D4", "/some !a3D4\r", "/some !\r"}) {
      CAPTURE(prefix);
      CHECK(receive_packets(accumulator, prefix).empty());
      CHECK(receive_packets(accumulator, "/some !a3D4\r\n") == expected);
    }
  }
}

TEST_CASE_FIXTURE(LogFixture, "Malformed footers are discarded before the next packet") {
  std::array<uint8_t, 32> buffer;
  const std::vector<std::string> expected{"/some !a3D4\r\n"};
  for (const bool check_crc : {false, true}) {
    CAPTURE(check_crc);
    PacketAccumulator accumulator(buffer, check_crc);
    for (const auto packet : {"/some !\n", "/some !\rX\r\n", "/some !a3\r\n", "/some !a3D45\r\n", "/some !a3D4\n", "/some !a3D4\rX\n"}) {
      CAPTURE(packet);
      CHECK(receive_packets(accumulator, packet).empty());
      CHECK(receive_packets(accumulator, "/some !a3D4\r\n") == expected);
    }
  }
}

TEST_CASE_FIXTURE(LogFixture, "A start symbol can replace a partial packet that exactly filled the buffer") {
  std::array<uint8_t, 6> buffer;
  PacketAccumulator accumulator(buffer, false);
  const std::vector<std::string> expected{"/ok!\r\n"};
  CHECK(receive_packets(accumulator, "/stale/ok!\r\n") == expected);
}

TEST_CASE_FIXTURE(LogFixture, "Buffer overflow discards the partial packet and permits the next start") {
  constexpr std::string_view msg = "/some !a3D4\r\n";
  std::array<uint8_t, msg.size() - 1> buffer;
  PacketAccumulator accumulator(buffer, false);
  SUBCASE("Overflow in the body") { CHECK(receive_packets(accumulator, "/longer than the buffer!\r\n").empty()); }
  SUBCASE("Only the final LF exceeds the buffer") { CHECK(receive_packets(accumulator, msg).empty()); }
  CHECK(contains("Buffer overflow. Discarding the accumulated data"));
  const std::vector<std::string> expected{"/ok!\r\n"};
  CHECK(receive_packets(accumulator, "/ok!\r\n") == expected);
}

TEST_CASE_FIXTURE(LogFixture, "An empty accumulator buffer receives no packets") {
  PacketAccumulator accumulator({}, false);
  CHECK(receive_packets(accumulator, "/!\r\n").empty());
}
