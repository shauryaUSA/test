// Tests for code generated from tests/schemas/legacy.yaml: the original
// schema of commit 25317ab, unchanged. Covers the scenarios of the original
// test.cpp (round trips, empty group, all/no optional fields, small buffer,
// corrupt input) against the current generator, plus hand-derived golden bytes.
// The schema has no namespace and no endian key, so everything is global and
// little endian.

#include "Decoder.h"
#include "Encoder.h"
#include "Msgs.h"
#include "test_util.h"

using tu::Bytes;
using tu::cat;
using tu::zeros;

namespace {
LoginRequest login() {
    LoginRequest m;
    set_text(m.Username, "testuser");
    set_text(m.Password, "password");
    return m;
}
NewOrder order() {
    NewOrder m;
    set_text(m.ClOrdID, "order123");
    m.OptionalFields.Price = 12345;
    NewOrder::InstrumentsEntry e;
    e.Side = 'B';
    set_text(e.Symbol, "AAPL");
    e.OrderQty = 100;
    m.Instruments.push_back(e);
    return m;
}
template <typename M>
void round_trip(const M& m) {
    Bytes wire;
    CHECK_STATUS(Encoder::encode(m, wire), Status::Ok);
    M decoded;
    CHECK_STATUS(Decoder::decode(wire, decoded), Status::Ok);
    CHECK(decoded == m);
}
}  // namespace

TEST(legacy_login_golden) {
    const Bytes golden = cat({
        {0x4C},                                                        // MessageType 76
        {0x74, 0x65, 0x73, 0x74, 0x75, 0x73, 0x65, 0x72, 0x00, 0x00},  // "testuser"
        {0x70, 0x61, 0x73, 0x73, 0x77, 0x6F, 0x72, 0x64, 0x00, 0x00},  // "password"
    });
    Bytes wire;
    CHECK_STATUS(Encoder::encode(login(), wire), Status::Ok);
    CHECK_BYTES(wire, golden);
    LoginRequest d;
    CHECK_STATUS(Decoder::decode(golden, d), Status::Ok);
    CHECK(d == login());
}

TEST(legacy_new_order_golden) {
    const Bytes golden = cat({
        {0x26},                                            // MessageType 38
        {0x6F, 0x72, 0x64, 0x65, 0x72, 0x31, 0x32, 0x33},  // "order123"
        zeros(12),                                         //   padding to 20
        {0x01},                                            // bitmap: Price
        {0x39, 0x30, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // Price 12345 = 0x3039 (LE)
        {0x01},                                            // 1 instrument
        {0x42},                                            //   Side 'B'
        {0x41, 0x41, 0x50, 0x4C, 0x00, 0x00, 0x00, 0x00},  //   Symbol "AAPL"
        {0x64, 0x00, 0x00, 0x00},                          //   OrderQty 100
    });
    Bytes wire;
    CHECK_STATUS(Encoder::encode(order(), wire), Status::Ok);
    CHECK_BYTES(wire, golden);
    NewOrder d;
    CHECK_STATUS(Decoder::decode(golden, d), Status::Ok);
    CHECK(d == order());
}

TEST(legacy_original_scenarios) {
    round_trip(login());
    round_trip(order());
    NewOrder empty;  // empty repeating group
    set_text(empty.ClOrdID, "order456");
    round_trip(empty);
    NewOrder full;  // all optional fields
    set_text(full.ClOrdID, "order789");
    full.OptionalFields.Price = 54321;
    full.OptionalFields.ExpireTime = 987654321;
    round_trip(full);
    NewOrder none;  // no optional fields
    set_text(none.ClOrdID, "order101");
    Bytes wire;
    CHECK_STATUS(Encoder::encode(none, wire), Status::Ok);
    NewOrder d;
    CHECK_STATUS(Decoder::decode(wire, d), Status::Ok);
    CHECK(!d.OptionalFields.Price && !d.OptionalFields.ExpireTime);
    Logout lo;
    set_text(lo.Reason, "done");
    round_trip(lo);
}

TEST(legacy_small_buffer_and_corruption) {
    std::uint8_t small[10];
    std::size_t written = 0;
    CHECK_STATUS(Encoder::encode(login(), small, sizeof(small), written), Status::BufferTooSmall);
    // The original test flipped byte 5 and accepted any outcome. Here the
    // message type byte is corrupted, which must be detected.
    Bytes wire;
    CHECK_STATUS(Encoder::encode(login(), wire), Status::Ok);
    wire[0] = static_cast<std::uint8_t>(~wire[0]);
    LoginRequest d;
    CHECK_STATUS(Decoder::decode(wire, d), Status::BadConstant);
    Bytes cut(wire.begin(), wire.begin() + 5);
    cut[0] = 0x4C;
    CHECK_STATUS(Decoder::decode(cut, d), Status::Truncated);
}

int main() { return tu::run_all("test_legacy (tests/schemas/legacy.yaml)"); }
