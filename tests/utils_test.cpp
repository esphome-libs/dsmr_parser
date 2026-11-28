#include "dsmr_parser/util.h"
#include "test_util.h"
#include <doctest.h>
#include <ostream>
#include <string>

using namespace dsmr_parser;

namespace {

constexpr std::string_view kTelegramBody = "/some !";
constexpr std::string_view kValidCrc = "a3D4";

std::string make_telegram(std::string_view crc) {
  std::string s(kTelegramBody);
  s.append(crc);
  s.append("\r\n");
  return s;
}

} // namespace

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram::from_bytes returns nullopt when telegram does not start with '/'") {
  const auto result = DsmrUnencryptedTelegram::from_bytes("XAAA\r\n!\r\n", false);
  CHECK(!result.has_value());
  CHECK(contains("does not start with"));
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram::from_bytes returns nullopt when telegram has no '!'") {
  const auto result = DsmrUnencryptedTelegram::from_bytes("/AAA\r\nfoo\r\n", false);
  CHECK(!result.has_value());
  CHECK(contains("missing '!'"));
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram includes the final CRLF when there is no CRC") {
  const auto input = make_telegram("");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, false);
  REQUIRE(result.has_value());
  CHECK(result->full_content() == input);
  CHECK(result->content_without_crc() == kTelegramBody);
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram preserves the CRC when verification is disabled") {
  const auto input = make_telegram("0000");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, false);
  REQUIRE(result.has_value());
  CHECK(result->full_content() == input);
  CHECK(result->content_without_crc() == kTelegramBody);
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram rejects bytes after the final CRLF") {
  for (const auto extra : {"x", "\r\n", "/next!\r\n"}) {
    CAPTURE(std::string_view(extra));
    const auto without_crc = make_telegram("") + extra;
    const auto with_crc = make_telegram(kValidCrc) + extra;
    CHECK_FALSE(DsmrUnencryptedTelegram::from_bytes(without_crc, false));
    CHECK_FALSE(DsmrUnencryptedTelegram::from_bytes(with_crc, false));
    CHECK_FALSE(DsmrUnencryptedTelegram::from_bytes(with_crc, true));
  }
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram requires a complete CRLF immediately after '!' or the four CRC characters") {
  for (const auto suffix : {"", "\r", "\n", "\n\r", "a3D4", "a3D4\r", "a3D4\n", "a3D4\n\r", "a3\r\n", "a3D45\r\n", "\rXXX\r\n"}) {
    CAPTURE(suffix);
    const auto input = std::string(kTelegramBody) + suffix;
    CHECK_FALSE(DsmrUnencryptedTelegram::from_bytes(input, false));
    CHECK_FALSE(DsmrUnencryptedTelegram::from_bytes(input, true));
  }
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram with valid CRC and crc_check=true succeeds") {
  const std::string input = make_telegram(kValidCrc);
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, true);
  REQUIRE(result.has_value());
  CHECK(result->full_content() == input);
  CHECK(result->content_without_crc() == kTelegramBody);
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram with invalid CRC and crc_check=true fails") {
  const std::string input = make_telegram("0000");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, true);
  CHECK(!result.has_value());
  CHECK(contains("CRC mismatch"));
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram with non-hex CRC characters and crc_check=true fails") {
  const std::string input = make_telegram("ZZZZ");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, true);
  CHECK(!result.has_value());
  CHECK(contains("Incorrect CRC character"));
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram with crc_check=true but no CRC bytes fails") {
  const auto input = make_telegram("");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, true);
  CHECK(!result.has_value());
  CHECK(contains("not have enough bytes for CRC"));
}

TEST_CASE_FIXTURE(LogFixture, "DsmrUnencryptedTelegram accepts lowercase hex CRC") {
  const std::string input = make_telegram("a3d4");
  const auto result = DsmrUnencryptedTelegram::from_bytes(input, true);
  REQUIRE(result.has_value());
  CHECK(result->content_without_crc() == kTelegramBody);
  CHECK(result->full_content() == input);
}
