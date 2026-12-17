// Tests for the code generated from ../schema.yaml (namespace boe, little endian).
//
// Golden byte vectors below are derived by hand from schema.yaml; each byte
// group is annotated with the field it encodes. They are NOT produced by the
// encoder under test.

#include "Decoder.h"
#include "Encoder.h"
#include "Msgs.h"
#include "test_util.h"

#include <cstring>

using namespace boe;
using tu::Bytes;
using tu::cat;
using tu::zeros;

namespace {

// ---------------------------------------------------------------- fixtures

// LoginRequest{SequenceNumber=0x01020304, Username="testuser", Password="password"}
LoginRequest login_sample() {
    LoginRequest m;
    m.SequenceNumber = 0x01020304u;
    set_text(m.Username, "testuser");
    set_text(m.Password, "password");
    return m;
}
// Total = 2 (SOM) + 2 (len) + 1 (type) + 4 (seq) + 10 + 10 = 29; length counts itself: 29 - 2 = 27.
const Bytes kLoginGolden = cat({
    {0xBA, 0xBA},                                            // StartOfMessage 0xBABA (LE)
    {0x1B, 0x00},                                            // MessageLength 27 (LE)
    {0x4C},                                                  // MessageType LoginRequest = 76
    {0x04, 0x03, 0x02, 0x01},                                // SequenceNumber 0x01020304 (LE)
    {0x74, 0x65, 0x73, 0x74, 0x75, 0x73, 0x65, 0x72, 0x00, 0x00},  // "testuser" NUL padded to 10
    {0x70, 0x61, 0x73, 0x73, 0x77, 0x6F, 0x72, 0x64, 0x00, 0x00},  // "password" NUL padded to 10
});

NewOrder order_full_sample() {
    NewOrder m;
    m.SequenceNumber = 0x0A0B0C0Du;
    set_text(m.ClOrdID, "ORD-1");
    m.OptionalFields.Price = 0x0102030405060708ULL;
    m.OptionalFields.TimeInForce = TimeInForce::IOC;
    m.OptionalFields.Account = std::array<char, 4>{'A', 'C', 'C', 'T'};
    NewOrder::InstrumentsEntry a;
    a.Side = Side::Buy;
    set_text(a.Symbol, "AAPL");
    a.OrderQty = 100;
    NewOrder::InstrumentsEntry b;
    b.Side = Side::Sell;
    set_text(b.Symbol, "MSFT");
    b.OrderQty = 0x12345678u;
    m.Instruments = {a, b};
    return m;
}
// Total = 31 (fixed part) + 8 (Price) + 2 (TimeInForce) + 4 (Account) + 2 * 13 (rows) = 71.
// MessageLength = 71 - 2 = 69 = 0x45.
const Bytes kOrderFullGolden = cat({
    {0xBA, 0xBA},                    // StartOfMessage
    {0x45, 0x00},                    // MessageLength 69
    {0x26},                          // MessageType NewOrder = 38
    {0x0D, 0x0C, 0x0B, 0x0A},        // SequenceNumber 0x0A0B0C0D
    {0x4F, 0x52, 0x44, 0x2D, 0x31},  // "ORD-1"
    zeros(15),                       //   ... NUL padding to 20
    {0x0D},                          // bitmap: bit0 Price | bit2 TimeInForce | bit3 Account = 0b1101
    {0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01},  // Price 0x0102030405060708 (LE)
    {0x03, 0x00},                    // TimeInForce IOC = 3 (uint16 LE)
    {0x41, 0x43, 0x43, 0x54},        // Account "ACCT"
    {0x02},                          // Instruments count = 2
    {0x31},                          //   [0] Side Buy = 49
    {0x41, 0x41, 0x50, 0x4C, 0x00, 0x00, 0x00, 0x00},  //   [0] Symbol "AAPL"
    {0x64, 0x00, 0x00, 0x00},        //   [0] OrderQty 100
    {0x32},                          //   [1] Side Sell = 50
    {0x4D, 0x53, 0x46, 0x54, 0x00, 0x00, 0x00, 0x00},  //   [1] Symbol "MSFT"
    {0x78, 0x56, 0x34, 0x12},        //   [1] OrderQty 0x12345678
});
// Offsets into kOrderFullGolden used by the corruption tests.
constexpr std::size_t kOrderBitmapOffset = 29;
constexpr std::size_t kOrderTifOffset = 38;
constexpr std::size_t kOrderCountOffset = 44;
constexpr std::size_t kOrderRow0SideOffset = 45;

// Default NewOrder: no optional fields, no rows, ClOrdID all NUL. Total 31, length 29.
const Bytes kOrderEmptyGolden = cat({
    {0xBA, 0xBA}, {0x1D, 0x00}, {0x26}, {0x00, 0x00, 0x00, 0x00}, zeros(20), {0x00}, {0x00},
});

Logout logout_sample() {
    Logout m;
    m.SequenceNumber = 7;
    set_text(m.Reason, "bye");
    return m;
}
// Total = 2 + 2 + 1 + 4 + 10 = 19, MessageLength = 17.
const Bytes kLogoutGolden = cat({
    {0xBA, 0xBA}, {0x11, 0x00}, {0x58},  // SOM, length 17, MessageType Logout = 88
    {0x07, 0x00, 0x00, 0x00},            // SequenceNumber 7
    {0x62, 0x79, 0x65}, zeros(7),        // Reason "bye"
});

template <typename M>
Bytes encode_ok(const M& m) {
    Bytes out;
    CHECK_STATUS(Encoder::encode(m, out), Status::Ok);
    CHECK(out.size() == Encoder::encoded_size(m));
    return out;
}

// Encodes `m`, checks the bytes against the hand-derived golden vector, then
// decodes the golden vector and checks it equals `expected`.
template <typename M>
void golden_check(const M& m, const Bytes& golden) {
    CHECK(golden.size() == Encoder::encoded_size(m));
    CHECK_BYTES(encode_ok(m), golden);
    M decoded;
    std::size_t consumed = 0;
    CHECK_STATUS(Decoder::decode(golden, decoded, &consumed), Status::Ok);
    CHECK(consumed == golden.size());
    CHECK(decoded == m);
}

template <typename M>
void round_trip(const M& m) {
    const Bytes wire = encode_ok(m);
    M decoded;
    std::size_t consumed = 0;
    CHECK_STATUS(Decoder::decode(wire, decoded, &consumed), Status::Ok);
    CHECK(consumed == wire.size());
    CHECK(decoded == m);
}

// Every strict prefix of a valid message must be rejected (as Truncated) without crashing.
template <typename M>
void all_prefixes_truncated(const Bytes& wire) {
    int bad = 0;
    for (std::size_t n = 0; n < wire.size(); ++n) {
        Bytes prefix(wire.begin(), wire.begin() + static_cast<std::ptrdiff_t>(n));
        M m;
        std::size_t consumed = 99;
        if (Decoder::decode(prefix.data(), prefix.size(), m, &consumed) != Status::Truncated || consumed != 0) ++bad;
    }
    CHECK(bad == 0);
}

// For every capacity below the encoded size, encode fails with BufferTooSmall
// and leaves the output buffer untouched.
template <typename M>
void all_small_buffers_rejected(const M& m) {
    const std::size_t need = Encoder::encoded_size(m);
    int bad = 0;
    for (std::size_t cap = 0; cap < need; ++cap) {
        Bytes buf(need + 8, 0xEE);
        std::size_t written = 123;
        const Status s = Encoder::encode(m, buf.data(), cap, written);
        bool untouched = true;
        for (std::uint8_t b : buf) untouched = untouched && b == 0xEE;
        if (s != Status::BufferTooSmall || written != 0 || !untouched) ++bad;
    }
    CHECK(bad == 0);
    // Exactly enough space succeeds and writes exactly `need` bytes.
    Bytes buf(need + 8, 0xEE);
    std::size_t written = 0;
    CHECK_STATUS(Encoder::encode(m, buf.data(), need, written), Status::Ok);
    CHECK(written == need);
    CHECK(buf[need] == 0xEE);
}

}  // namespace

// ---------------------------------------------------------------- schema-level facts

TEST(enum_values_match_schema) {
    CHECK(static_cast<int>(MessageType::LoginRequest) == 76);
    CHECK(static_cast<int>(MessageType::NewOrder) == 38);
    CHECK(static_cast<int>(MessageType::Logout) == 88);
    CHECK(static_cast<int>(Side::Buy) == 49);
    CHECK(static_cast<int>(Side::Sell) == 50);
    CHECK(sizeof(TimeInForce) == 2);
    CHECK(static_cast<int>(TimeInForce::GTD) == 6);
    CHECK(constants::StartOfMessage == 0xBABA);
    CHECK(std::strcmp(to_string(Side::Sell), "Sell") == 0);
    CHECK(std::strcmp(to_string(static_cast<Side>(7)), "<invalid Side>") == 0);
    CHECK(is_valid(TimeInForce::IOC));
    CHECK(!is_valid(static_cast<TimeInForce>(4)));
    CHECK(std::strcmp(to_string(Status::BadBitfield), "BadBitfield") == 0);
}

TEST(sizes_match_schema) {
    CHECK(LoginRequest::kMinWireSize == 29);
    CHECK(LoginRequest::kFixedWireSize);
    CHECK(NewOrder::kMinWireSize == 31);
    CHECK(!NewOrder::kFixedWireSize);
    CHECK(NewOrder::kMaxInstruments == 10);
    CHECK(Logout::kMinWireSize == 19);
    CHECK(Encoder::encoded_size(order_full_sample()) == 71);
}

TEST(text_helpers) {
    std::array<char, 4> t{};
    set_text(t, "ab");
    CHECK(t[0] == 'a' && t[1] == 'b' && t[2] == '\0' && t[3] == '\0');
    CHECK(get_text(t) == "ab");
    set_text(t, "abcdef");  // truncated to the field width
    CHECK(get_text(t) == "abcd");
    set_text(t, "");
    CHECK(get_text(t).empty());
}

TEST(equality_detects_every_field) {
    const NewOrder base = order_full_sample();
    NewOrder m = base;
    CHECK(m == base);
    m.SequenceNumber++;
    CHECK(m != base);
    m = base;
    m.ClOrdID[19] = 'x';
    CHECK(m != base);
    m = base;
    m.OptionalFields.Price.reset();
    CHECK(m != base);
    m = base;
    m.OptionalFields.ExpireTime = 0;
    CHECK(m != base);
    m = base;
    m.OptionalFields.TimeInForce = TimeInForce::GTD;
    CHECK(m != base);
    m = base;
    (*m.OptionalFields.Account)[0] = 'Z';
    CHECK(m != base);
    m = base;
    m.Instruments[1].OrderQty++;
    CHECK(m != base);
    m = base;
    m.Instruments[0].Side = Side::Sell;
    CHECK(m != base);
    m = base;
    m.Instruments[0].Symbol[7] = 'Q';
    CHECK(m != base);
    m = base;
    m.Instruments.pop_back();
    CHECK(m != base);
}

// ---------------------------------------------------------------- golden vectors

TEST(golden_login_request) { golden_check(login_sample(), kLoginGolden); }
TEST(golden_new_order_full) { golden_check(order_full_sample(), kOrderFullGolden); }
TEST(golden_new_order_empty) { golden_check(NewOrder{}, kOrderEmptyGolden); }
TEST(golden_logout) { golden_check(logout_sample(), kLogoutGolden); }

TEST(golden_new_order_expire_time_only) {
    NewOrder m;
    m.OptionalFields.ExpireTime = 0xDEADBEEFu;
    // 31 + 4 = 35 bytes, length 33 = 0x21, bitmap bit1 = 0x02.
    const Bytes golden = cat({
        {0xBA, 0xBA}, {0x21, 0x00}, {0x26}, zeros(4), zeros(20),
        {0x02},                    // bitmap: ExpireTime
        {0xEF, 0xBE, 0xAD, 0xDE},  // ExpireTime 0xDEADBEEF (LE)
        {0x00},                    // no instruments
    });
    golden_check(m, golden);
}

// ---------------------------------------------------------------- round trips

TEST(round_trip_login_request) {
    round_trip(login_sample());
    round_trip(LoginRequest{});
    LoginRequest m;
    m.SequenceNumber = 0xFFFFFFFFu;
    m.Username.fill('\xFF');  // high-bit bytes survive
    set_text(m.Password, "0123456789");  // exactly fills the field, no NUL
    round_trip(m);
}

TEST(round_trip_new_order_variants) {
    round_trip(order_full_sample());
    round_trip(NewOrder{});
    // Each optional field on its own.
    for (int bit = 0; bit < 4; ++bit) {
        NewOrder m;
        set_text(m.ClOrdID, "solo");
        if (bit == 0) m.OptionalFields.Price = 1;
        if (bit == 1) m.OptionalFields.ExpireTime = 2;
        if (bit == 2) m.OptionalFields.TimeInForce = TimeInForce::GTD;
        if (bit == 3) m.OptionalFields.Account = std::array<char, 4>{'x', 'y', 'z', 'w'};
        round_trip(m);
    }
    // All optional fields, maximum number of rows.
    NewOrder m = order_full_sample();
    m.OptionalFields.ExpireTime = 0xFFFFFFFFu;
    m.OptionalFields.Price = 0xFFFFFFFFFFFFFFFFULL;
    m.Instruments.clear();
    for (std::uint32_t i = 0; i < NewOrder::kMaxInstruments; ++i) {
        NewOrder::InstrumentsEntry e;
        e.Side = (i % 2) ? Side::Sell : Side::Buy;
        set_text(e.Symbol, "SYM" + std::to_string(i));
        e.OrderQty = i * 1000u;
        m.Instruments.push_back(e);
    }
    round_trip(m);
    CHECK(Encoder::encoded_size(m) == 31 + 8 + 4 + 2 + 4 + 10 * 13);
}

TEST(round_trip_logout) {
    round_trip(logout_sample());
    round_trip(Logout{});
}

TEST(decode_resets_previous_contents) {
    NewOrder target = order_full_sample();  // stale data that must not survive
    CHECK_STATUS(Decoder::decode(kOrderEmptyGolden, target), Status::Ok);
    CHECK(target == NewOrder{});
}

TEST(decode_ignores_trailing_bytes_and_reports_consumed) {
    Bytes stream = cat({kLogoutGolden, kLoginGolden});
    Logout lo;
    std::size_t used = 0;
    CHECK_STATUS(Decoder::decode(stream, lo, &used), Status::Ok);
    CHECK(used == kLogoutGolden.size());
    CHECK(lo == logout_sample());
    LoginRequest li;
    CHECK_STATUS(Decoder::decode(stream.data() + used, stream.size() - used, li, &used), Status::Ok);
    CHECK(used == kLoginGolden.size());
    CHECK(li == login_sample());
}

// ---------------------------------------------------------------- negative: decode

TEST(truncated_inputs_rejected) {
    all_prefixes_truncated<LoginRequest>(kLoginGolden);
    all_prefixes_truncated<NewOrder>(kOrderFullGolden);
    all_prefixes_truncated<NewOrder>(kOrderEmptyGolden);
    all_prefixes_truncated<Logout>(kLogoutGolden);
}

TEST(null_input_rejected) {
    LoginRequest m;
    CHECK_STATUS(Decoder::decode(nullptr, 0, m), Status::Truncated);
    CHECK_STATUS(Decoder::decode(nullptr, 100, m), Status::Truncated);
}

TEST(bad_start_of_message) {
    Bytes w = kLoginGolden;
    w[0] = 0xBB;
    LoginRequest m;
    CHECK_STATUS(Decoder::decode(w, m), Status::BadConstant);
    w = kLoginGolden;
    w[1] = 0x00;
    CHECK_STATUS(Decoder::decode(w, m), Status::BadConstant);
}

TEST(wrong_message_type) {
    Logout lo;
    CHECK_STATUS(Decoder::decode(kLoginGolden, lo), Status::BadConstant);
    LoginRequest li;
    CHECK_STATUS(Decoder::decode(kOrderEmptyGolden, li), Status::BadConstant);
    NewOrder no;
    CHECK_STATUS(Decoder::decode(kLogoutGolden, no), Status::BadConstant);
}

TEST(bad_length_field) {
    LoginRequest m;
    Bytes w = kLoginGolden;
    w[2] = 0x00;  // length 0: smaller than the length field itself
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
    w[2] = 0x01;  // length 1: still smaller than 2
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
    w[2] = 0x1A;  // 26: one byte short of the content
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
    w[2] = 0x02;  // 2: only the length field, MessageType falls outside the frame
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);

    Bytes longer = kLoginGolden;
    longer.push_back(0x00);
    longer[2] = 0x1C;  // 28: frame has one extra byte the schema does not define
    CHECK_STATUS(Decoder::decode(longer, m), Status::BadLength);

    w = kLoginGolden;
    w[2] = 0x1C;  // 28 but the buffer holds only 29 bytes in total (needs 30)
    CHECK_STATUS(Decoder::decode(w, m), Status::Truncated);
    w[2] = 0xFF;
    w[3] = 0xFF;  // 65535
    CHECK_STATUS(Decoder::decode(w, m), Status::Truncated);
}

TEST(length_smaller_than_itself_never_reads_past_input) {
    // Only the first 4 bytes are passed to the decoder; the backing storage
    // beyond them holds a NewOrder whose bitmap has undefined bits. A decoder
    // that accepted length 0/1 (smaller than the 2-byte length field) and kept
    // reading would reach that bitmap and report BadBitfield instead.
    for (std::uint8_t len_byte : {std::uint8_t{0}, std::uint8_t{1}}) {
        Bytes storage = kOrderFullGolden;
        storage[2] = len_byte;
        storage[3] = 0x00;
        storage[kOrderBitmapOffset] = 0xF0;
        NewOrder m;
        CHECK_STATUS(Decoder::decode(storage.data(), 4, m), Status::BadLength);
    }
}

TEST(corrupt_frame_followed_by_trailing_bytes) {
    // MessageLength says the frame ends right before the bitmap (27 -> 29 bytes),
    // but the buffer continues with an invalid bitmap byte and more data. The
    // decoder must stop at the frame boundary (BadLength), not read on into the
    // trailing bytes (which would report BadBitfield or worse).
    Bytes w = kOrderEmptyGolden;
    w[2] = 27;
    w[kOrderBitmapOffset] = 0xF0;
    w.insert(w.end(), {0x05, 0x31, 0x41, 0x41});
    NewOrder m;
    std::size_t used = 7;
    CHECK_STATUS(Decoder::decode(w, m, &used), Status::BadLength);
    CHECK(used == 0);
    // Same frame with a valid bitmap following: still BadLength, never Ok.
    w[kOrderBitmapOffset] = 0x00;
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
    // Frame one byte short of a complete message whose last byte exists in the buffer.
    Bytes v = cat({kLoginGolden, Bytes{0x00, 0x00}});
    v[2] = 26;
    LoginRequest li;
    CHECK_STATUS(Decoder::decode(v, li), Status::BadLength);
}

TEST(bad_enum_values) {
    NewOrder m;
    Bytes w = kOrderFullGolden;
    w[kOrderRow0SideOffset] = 0x33;  // Side '3' is not defined
    CHECK_STATUS(Decoder::decode(w, m), Status::BadEnum);
    w = kOrderFullGolden;
    w[kOrderTifOffset] = 0x04;  // TimeInForce 4 is not defined
    CHECK_STATUS(Decoder::decode(w, m), Status::BadEnum);
    w = kOrderFullGolden;
    w[kOrderTifOffset + 1] = 0x01;  // TimeInForce 0x0103: high byte matters too
    CHECK_STATUS(Decoder::decode(w, m), Status::BadEnum);
}

TEST(unknown_bitfield_bits) {
    NewOrder m;
    for (int bit = 4; bit < 8; ++bit) {
        Bytes w = kOrderEmptyGolden;
        w[kOrderBitmapOffset] = static_cast<std::uint8_t>(1u << bit);
        CHECK_STATUS(Decoder::decode(w, m), Status::BadBitfield);
    }
}

TEST(bad_group_counts) {
    NewOrder m;
    Bytes w = kOrderFullGolden;
    w[kOrderCountOffset] = 11;  // above max_count 10
    CHECK_STATUS(Decoder::decode(w, m), Status::GroupTooLarge);
    w[kOrderCountOffset] = 0xFF;
    CHECK_STATUS(Decoder::decode(w, m), Status::GroupTooLarge);
    w[kOrderCountOffset] = 3;  // claims 3 rows; the frame only holds 2
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
    w[kOrderCountOffset] = 1;  // claims 1 row; 13 bytes left over in the frame
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
}

TEST(optional_field_presence_bit_without_data) {
    // Bitmap says Price is present but the frame ends right after the bitmap.
    Bytes w = kOrderEmptyGolden;
    w[kOrderBitmapOffset] = 0x01;
    NewOrder m;
    CHECK_STATUS(Decoder::decode(w, m), Status::BadLength);
}

// ---------------------------------------------------------------- negative: encode

TEST(encode_small_buffers) {
    all_small_buffers_rejected(login_sample());
    all_small_buffers_rejected(order_full_sample());
    all_small_buffers_rejected(logout_sample());
    std::size_t written = 5;
    CHECK_STATUS(Encoder::encode(login_sample(), nullptr, 1000, written), Status::BufferTooSmall);
    CHECK(written == 0);
}

namespace {
template <typename M>
void encode_fails_untouched(const M& m, Status want) {
    Bytes buf(Encoder::encoded_size(m) + 64, 0xEE);
    std::size_t written = 77;
    CHECK_STATUS(Encoder::encode(m, buf.data(), buf.size(), written), want);
    CHECK(written == 0);
    bool untouched = true;
    for (std::uint8_t b : buf) untouched = untouched && b == 0xEE;
    CHECK(untouched);
}
}  // namespace

TEST(encode_failures_write_nothing) {
    NewOrder m = order_full_sample();
    m.Instruments.resize(NewOrder::kMaxInstruments + 1, order_full_sample().Instruments[0]);
    encode_fails_untouched(m, Status::GroupTooLarge);
    m = order_full_sample();
    m.Instruments[1].Side = static_cast<Side>(0x7F);
    encode_fails_untouched(m, Status::BadEnum);  // enum in a group row
    m = order_full_sample();
    m.OptionalFields.TimeInForce = static_cast<TimeInForce>(999);
    encode_fails_untouched(m, Status::BadEnum);  // optional enum
}

TEST(encode_rejects_too_many_rows) {
    NewOrder m = order_full_sample();
    const NewOrder::InstrumentsEntry row = m.Instruments[0];
    m.Instruments.resize(NewOrder::kMaxInstruments + 1, row);
    Bytes out{1, 2, 3};
    CHECK_STATUS(Encoder::encode(m, out), Status::GroupTooLarge);
    CHECK(out.empty());
    m.Instruments.resize(300, row);  // also more than a uint8_t count can hold
    CHECK_STATUS(Encoder::encode(m, out), Status::GroupTooLarge);
}

TEST(encode_rejects_invalid_enums) {
    NewOrder m = order_full_sample();
    m.Instruments[1].Side = static_cast<Side>(0x7F);
    Bytes out;
    CHECK_STATUS(Encoder::encode(m, out), Status::BadEnum);
    m = order_full_sample();
    m.OptionalFields.TimeInForce = static_cast<TimeInForce>(999);
    CHECK_STATUS(Encoder::encode(m, out), Status::BadEnum);
    m.OptionalFields.TimeInForce.reset();  // absent optional is not validated
    CHECK_STATUS(Encoder::encode(m, out), Status::Ok);
}

// ---------------------------------------------------------------- fuzzing

namespace {
// Decode arbitrary bytes as M. Must never crash; when it succeeds, the
// encoding is canonical, so re-encoding reproduces the consumed bytes exactly.
template <typename M>
bool fuzz_one(const Bytes& input, int& accepted) {
    M m;
    std::size_t used = 0;
    if (Decoder::decode(input, m, &used) != Status::Ok) return true;
    ++accepted;
    Bytes again;
    if (Encoder::encode(m, again) != Status::Ok) return false;
    return used <= input.size() && again == Bytes(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(used));
}
}  // namespace

TEST(fuzz_random_and_mutated_inputs) {
    tu::Rng rng(0x5EED1234ABCDULL);
    int mismatches = 0;
    int accepted_random = 0;
    int accepted_mutated = 0;
    // Random bytes, half of them with a plausible header so decoding gets further.
    for (int i = 0; i < 20000; ++i) {
        Bytes in(rng.below(96));
        for (auto& b : in) b = rng.byte();
        if (i % 2 == 0 && in.size() >= 5) {
            in[0] = 0xBA;
            in[1] = 0xBA;
            in[2] = static_cast<std::uint8_t>(in.size() - 2);
            in[3] = 0;
            const std::uint8_t types[] = {76, 38, 88};
            in[4] = types[rng.below(3)];
        }
        if (!fuzz_one<LoginRequest>(in, accepted_random)) ++mismatches;
        if (!fuzz_one<NewOrder>(in, accepted_random)) ++mismatches;
        if (!fuzz_one<Logout>(in, accepted_random)) ++mismatches;
    }
    // Byte flips of valid messages.
    const Bytes* seeds[] = {&kLoginGolden, &kOrderFullGolden, &kOrderEmptyGolden, &kLogoutGolden};
    for (int i = 0; i < 20000; ++i) {
        Bytes in = *seeds[rng.below(4)];
        const std::size_t flips = 1 + rng.below(3);
        for (std::size_t k = 0; k < flips; ++k) in[rng.below(in.size())] = rng.byte();
        if (rng.below(4) == 0) in.resize(rng.below(in.size() + 1));
        if (!fuzz_one<LoginRequest>(in, accepted_mutated)) ++mismatches;
        if (!fuzz_one<NewOrder>(in, accepted_mutated)) ++mismatches;
        if (!fuzz_one<Logout>(in, accepted_mutated)) ++mismatches;
    }
    std::printf("    fuzz: accepted %d random and %d mutated inputs, %d re-encode mismatches\n",
                accepted_random, accepted_mutated, mismatches);
    CHECK(mismatches == 0);
    CHECK(accepted_mutated > 0);  // the canonical-re-encode property was actually exercised
}

int main() { return tu::run_all("test_codec (schema.yaml)"); }
