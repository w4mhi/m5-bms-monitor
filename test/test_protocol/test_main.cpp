#include <unity.h>
#include <algorithm>
#include "../fixtures/frames.h"
#include "core/EcoWorthyProtocol.h"

using namespace bms;
using namespace bms::proto;

void setUp() {}
void tearDown() {}

static Frame parseHex(const char* h) {
  auto bytes = fixtures::hex(h);
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Ok), static_cast<int>(parseFrame(bytes.data(), bytes.size(), f)));
  return f;
}

void test_build_request_matches_capture() {
  const uint8_t expInfo[] = {0xAA, 0x21, 0x00, 0x21, 0x00};
  const uint8_t expHandshake[] = {0xAA, 0x00, 0x00, 0x00, 0x00};
  auto info = buildRequest(kCmdInfo);
  auto hs = buildRequest(kCmdHandshake);
  TEST_ASSERT_EQUAL(5, info.size());
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expInfo, info.data(), 5);
  TEST_ASSERT_EQUAL_UINT8_ARRAY(expHandshake, hs.data(), 5);
}

void test_decode_info_1A2B() {
  Frame f = parseHex(fixtures::kInfo1A2B);
  TEST_ASSERT_EQUAL_HEX8(0x21, f.cmd);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(f.payload, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 13.350f, r.voltage_v);
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 0.0f, r.current_a);
  TEST_ASSERT_EQUAL_UINT8(99, r.soc_pct);
  TEST_ASSERT_EQUAL_UINT8(100, r.soh_pct);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 19.89f, r.remaining_ah);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 20.00f, r.full_ah);
  TEST_ASSERT_EQUAL_UINT16(0, r.cycles);
  const int8_t temps[] = {21, 26, 26, 26, 22, 26};
  TEST_ASSERT_EQUAL_INT8_ARRAY(temps, r.temps_c.data(), 6);
}

void test_decode_info_3C4D() {
  Frame f = parseHex(fixtures::kInfo3C4D);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(f.payload, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, 13.460f, r.voltage_v);
  TEST_ASSERT_FLOAT_WITHIN(0.005f, 19.90f, r.remaining_ah);
}

void test_decode_cells_1A2B() {
  Frame f = parseHex(fixtures::kCells1A2B);
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(f.payload, r));
  TEST_ASSERT_EQUAL_UINT8(4, r.cell_count);
  const uint16_t cells[] = {3332, 3345, 3343, 3331};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(cells, r.cells_mv.data(), 4);
  TEST_ASSERT_EQUAL_UINT16(3331, r.cellMinMv());
  TEST_ASSERT_EQUAL_UINT16(3345, r.cellMaxMv());
  TEST_ASSERT_EQUAL_UINT16(14, r.cellSpreadMv());
}

void test_decode_cells_with_count_prefix() {
  std::vector<uint8_t> p = {0x02, 0x04, 0x0d, 0x11, 0x0d};  // count 2: 3332, 3345
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(p, r));
  TEST_ASSERT_EQUAL_UINT8(2, r.cell_count);
  TEST_ASSERT_EQUAL_UINT16(3345, r.cells_mv[1]);
}

void test_negative_current_and_temperature() {
  std::vector<uint8_t> p(26, 0);
  p[0] = 0x90; p[1] = 0x33;                              // 13200 mV
  p[4] = 0x3C; p[5] = 0xF6; p[6] = 0xFF; p[7] = 0xFF;  // -2500 mA
  p[20] = 0xFB;                                          // -5 C
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeInfo(p, r));
  TEST_ASSERT_FLOAT_WITHIN(0.0005f, -2.5f, r.current_a);
  TEST_ASSERT_FLOAT_WITHIN(0.01f, -33.0f, r.power_w);
  TEST_ASSERT_EQUAL_INT8(-5, r.temps_c[0]);
}

void test_bad_checksum_rejected() {
  auto bytes = fixtures::hex(fixtures::kInfo1A2B);
  bytes[5] ^= 0x01;
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::BadChecksum),
                    static_cast<int>(parseFrame(bytes.data(), bytes.size(), f)));
}

void test_short_frame_is_incomplete() {
  auto bytes = fixtures::hex(fixtures::kInfo1A2B);
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Incomplete), static_cast<int>(parseFrame(bytes.data(), 20, f)));
}

void test_bad_header_rejected() {
  const uint8_t junk[] = {0x55, 0x21, 0x00, 0x21, 0x00};
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::BadHeader), static_cast<int>(parseFrame(junk, 5, f)));
}

void test_short_info_payload_rejected() {
  std::vector<uint8_t> p(10, 0);
  BatteryReading r;
  TEST_ASSERT_FALSE(decodeInfo(p, r));
}

void test_assembler_reassembles_20_byte_chunks() {
  auto bytes = fixtures::hex(fixtures::kCells3C4D);
  FrameAssembler a;
  for (size_t i = 0; i < bytes.size(); i += 20) {
    TEST_ASSERT_FALSE(a.complete());
    a.feed(bytes.data() + i, std::min<size_t>(20, bytes.size() - i));
  }
  TEST_ASSERT_TRUE(a.complete());
  Frame f;
  TEST_ASSERT_EQUAL(static_cast<int>(ParseStatus::Ok), static_cast<int>(a.result(f)));
  BatteryReading r;
  TEST_ASSERT_TRUE(decodeCells(f.payload, r));
  const uint16_t cells[] = {3374, 3373, 3368, 3347};
  TEST_ASSERT_EQUAL_UINT16_ARRAY(cells, r.cells_mv.data(), 4);
}

void test_assembler_ignores_noise_before_frame() {
  FrameAssembler a;
  const uint8_t noise[] = {0x01, 0x02};
  a.feed(noise, 2);
  TEST_ASSERT_EQUAL(0, a.size());
  auto bytes = fixtures::hex(fixtures::kInfo3C4D);
  a.feed(bytes.data(), bytes.size());
  TEST_ASSERT_TRUE(a.complete());
}

void test_looks_like_eco_worthy() {
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("ECO1A2B", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("eco3c4d", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("DCH-1", false));
  TEST_ASSERT_TRUE(looksLikeEcoWorthy("", true));
  TEST_ASSERT_FALSE(looksLikeEcoWorthy("JBL Flip", false));
}

int main() {
  UNITY_BEGIN();
  RUN_TEST(test_build_request_matches_capture);
  RUN_TEST(test_decode_info_1A2B);
  RUN_TEST(test_decode_info_3C4D);
  RUN_TEST(test_decode_cells_1A2B);
  RUN_TEST(test_decode_cells_with_count_prefix);
  RUN_TEST(test_negative_current_and_temperature);
  RUN_TEST(test_bad_checksum_rejected);
  RUN_TEST(test_short_frame_is_incomplete);
  RUN_TEST(test_bad_header_rejected);
  RUN_TEST(test_short_info_payload_rejected);
  RUN_TEST(test_assembler_reassembles_20_byte_chunks);
  RUN_TEST(test_assembler_ignores_noise_before_frame);
  RUN_TEST(test_looks_like_eco_worthy);
  return UNITY_END();
}
