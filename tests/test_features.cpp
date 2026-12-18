// Tests for the code generated from tests/schemas/features.yaml (namespace
// feat, big endian by default). Golden byte vectors are derived by hand from
// that schema and annotated field by field; none come from the encoder.

#include "Decoder.h"
#include "Encoder.h"
#include "Msgs.h"
#include "test_util.h"

#include <limits>

using namespace feat;
using tu::Bytes;
using tu::cat;
using tu::zeros;

namespace {

template <typename M>
Bytes encode_ok(const M& m) {
    Bytes out;
    CHECK_STATUS(Encoder::encode(m, out), Status::Ok);
    CHECK(out.size() == Encoder::encoded_size(m));
    return out;
}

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

template <typename M>
void all_prefixes_truncated(const Bytes& wire) {
    int bad = 0;
    for (std::size_t n = 0; n < wire.size(); ++n) {
        Bytes prefix(wire.begin(), wire.begin() + static_cast<std::ptrdiff_t>(n));
        M m;
        if (Decoder::decode(prefix.data(), prefix.size(), m) != Status::Truncated) ++bad;
    }
    CHECK(bad == 0);
}

// Encode must fail with `want` through the raw-buffer API and leave the
// (amply sized) output buffer completely untouched.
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

template <typename M>
Status decode_status(const Bytes& w) {
    M m;
    return Decoder::decode(w, m);
}

// ---------------------------------------------------------------- Numbers

Numbers numbers_sample() {
    Numbers m;
    m.U8 = 0x01;
    m.U16 = 0x0203;
    m.U32 = 0x04050607u;
    m.U64 = 0x08090A0B0C0D0E0FULL;
    m.I8 = -1;
    m.I16 = -2;
    m.I32 = std::numeric_limits<std::int32_t>::min();
    m.I64 = std::numeric_limits<std::int64_t>::min();
    m.LittleU32 = 0x11223344u;
    m.LittleI16 = -3;
    m.KindBig = Kind::Alpha;
    m.KindLittle = Kind::Beta;
    m.Letter = 'z';
    return m;
}
// Size excludes itself and everything before it: 50 - (4 + 1 + 4) = 41.
const Bytes kNumbersGolden = cat({
    {0xCA, 0xFE, 0xF0, 0x0D},  // Magic 0xCAFEF00D (BE)
    {0x4E},                    // Tag 'N'
    {0x00, 0x00, 0x00, 0x29},  // Size 41 (uint32 BE)
    {0x01},                    // U8
    {0x02, 0x03},              // U16 0x0203 (BE)
    {0x04, 0x05, 0x06, 0x07},  // U32 (BE)
    {0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F},  // U64 (BE)
    {0xFF},                    // I8 -1
    {0xFF, 0xFE},              // I16 -2 (BE two's complement)
    {0x80, 0x00, 0x00, 0x00},  // I32 INT32_MIN
    {0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // I64 INT64_MIN
    {0x44, 0x33, 0x22, 0x11},  // LittleU32 0x11223344 (LE override)
    {0xFD, 0xFF},              // LittleI16 -3 (LE override)
    {0x01, 0x02},              // KindBig Alpha 0x0102 (BE)
    {0xFE, 0xFF},              // KindLittle Beta 0xFFFE (LE override)
    {0x7A},                    // Letter 'z'
});
constexpr std::size_t kNumbersSizeOffset = 5;
constexpr std::size_t kNumbersKindBigOffset = 45;
constexpr std::size_t kNumbersKindLittleOffset = 47;

}  // namespace

TEST(numbers_golden) { golden_check(numbers_sample(), kNumbersGolden); }

TEST(numbers_round_trip_extremes) {
    Numbers hi;
    hi.U8 = std::numeric_limits<std::uint8_t>::max();
    hi.U16 = std::numeric_limits<std::uint16_t>::max();
    hi.U32 = std::numeric_limits<std::uint32_t>::max();
    hi.U64 = std::numeric_limits<std::uint64_t>::max();
    hi.I8 = std::numeric_limits<std::int8_t>::max();
    hi.I16 = std::numeric_limits<std::int16_t>::max();
    hi.I32 = std::numeric_limits<std::int32_t>::max();
    hi.I64 = std::numeric_limits<std::int64_t>::max();
    hi.LittleU32 = std::numeric_limits<std::uint32_t>::max();
    hi.LittleI16 = std::numeric_limits<std::int16_t>::min();
    hi.KindBig = Kind::Beta;
    hi.KindLittle = Kind::Alpha;
    hi.Letter = '\x80';
    round_trip(hi);
    Numbers lo = hi;
    lo.I8 = std::numeric_limits<std::int8_t>::min();
    lo.I16 = std::numeric_limits<std::int16_t>::min();
    lo.I32 = std::numeric_limits<std::int32_t>::min();
    lo.I64 = std::numeric_limits<std::int64_t>::min();
    lo.U8 = 0;
    lo.U64 = 0;
    lo.Letter = '\0';
    round_trip(lo);
    CHECK(lo != hi);
    round_trip(numbers_sample());
}

TEST(numbers_constants_and_sizes) {
    CHECK(constants::Magic == 0xCAFEF00Du);
    CHECK(constants::Version == -2);
    CHECK(Numbers::Magic == 0xCAFEF00Du);
    CHECK(Numbers::Tag == 'N');
    CHECK(Numbers::kMinWireSize == 50);
    CHECK(Numbers::kFixedWireSize);
    CHECK(sizeof(Kind) == 2);
}

TEST(numbers_default_has_invalid_enum) {
    // Kind has no enumerator with value 0, so a default-constructed Numbers is not encodable.
    Bytes out{9};
    CHECK_STATUS(Encoder::encode(Numbers{}, out), Status::BadEnum);
    CHECK(out.empty());
}

TEST(numbers_negative) {
    all_prefixes_truncated<Numbers>(kNumbersGolden);
    Bytes w = kNumbersGolden;
    w[0] = 0xCB;
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadConstant);  // Magic
    w = kNumbersGolden;
    w[4] = 'M';
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadConstant);  // Tag
    w = kNumbersGolden;
    w[kNumbersSizeOffset + 3] = 40;
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadLength);  // frame one byte short
    w[kNumbersSizeOffset + 3] = 0;
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadLength);  // empty frame
    w[kNumbersSizeOffset + 3] = 42;
    CHECK_STATUS(decode_status<Numbers>(w), Status::Truncated);  // frame longer than input
    w.push_back(0);
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadLength);  // frame has an undefined extra byte
    w = kNumbersGolden;
    w[kNumbersSizeOffset] = 0x80;  // Size 0x80000029 (BE): would be 41 if read little endian
    CHECK_STATUS(decode_status<Numbers>(w), Status::Truncated);
    w = kNumbersGolden;
    w[kNumbersKindBigOffset + 1] = 0x03;  // Kind 0x0103 undefined
    CHECK_STATUS(decode_status<Numbers>(w), Status::BadEnum);
}

TEST(numbers_little_endian_override_is_honoured) {
    // KindLittle bytes "02 01" read little endian = 0x0102 = Alpha (valid);
    // "01 02" = 0x0201 (invalid). Big-endian reading would give the opposite.
    Bytes w = kNumbersGolden;
    w[kNumbersKindLittleOffset] = 0x02;
    w[kNumbersKindLittleOffset + 1] = 0x01;
    Numbers m;
    CHECK_STATUS(Decoder::decode(w, m), Status::Ok);
    CHECK(m.KindLittle == Kind::Alpha);
    w[kNumbersKindLittleOffset] = 0x01;
    w[kNumbersKindLittleOffset + 1] = 0x02;
    CHECK_STATUS(Decoder::decode(w, m), Status::BadEnum);
}

// ---------------------------------------------------------------- Optionals

namespace {
Optionals optionals_sample() {
    Optionals m;
    m.Opt.F0 = 0xAB;
    m.Opt.F2 = -5;
    m.Opt.F4 = std::array<char, 3>{'x', 'y', 'z'};
    m.Opt.F6 = Flag::Set;
    m.Opt.F7 = 0x0102030405060708ULL;
    m.Opt.F8 = 0x1234;
    m.Wide.W0 = 0x7F;
    return m;
}
const Bytes kOptionalsGolden = cat({
    {0xFE},                    // Version -2
    {0xD5, 0x01},              // Opt bitmap: bits 0,2,4,6,7 in byte 0 (0xD5), bit 8 in byte 1
    {0xAB},                    // F0
    {0xFF, 0xFF, 0xFF, 0xFB},  // F2 -5 (int32 BE)
    {0x78, 0x79, 0x7A},        // F4 "xyz"
    {0x01},                    // F6 Flag::Set
    {0x08, 0x07, 0x06, 0x05, 0x04, 0x03, 0x02, 0x01},  // F7 (LE override)
    {0x12, 0x34},              // F8 0x1234 (BE)
    {0x01, 0x00, 0x00},        // Wide bitmap (3 bytes): bit 0
    {0x7F},                    // W0
});
}  // namespace

TEST(optionals_golden) {
    golden_check(optionals_sample(), kOptionalsGolden);
    golden_check(Optionals{}, Bytes{0xFE, 0x00, 0x00, 0x00, 0x00, 0x00});
    Optionals odd;
    odd.Opt.F1 = 0xBEEF;
    odd.Opt.F3 = 'q';
    odd.Opt.F5 = Kind::Alpha;
    golden_check(odd, cat({
        {0xFE},
        {0x2A, 0x00},  // bits 1, 3, 5
        {0xBE, 0xEF},  // F1 (BE)
        {0x71},        // F3 'q'
        {0x01, 0x02},  // F5 Alpha (BE)
        {0x00, 0x00, 0x00},
    }));
}

TEST(optionals_each_bit_round_trips) {
    for (int bit = 0; bit < 10; ++bit) {
        Optionals m;
        switch (bit) {
        case 0: m.Opt.F0 = 0; break;
        case 1: m.Opt.F1 = 65535; break;
        case 2: m.Opt.F2 = std::numeric_limits<std::int32_t>::min(); break;
        case 3: m.Opt.F3 = '\0'; break;
        case 4: m.Opt.F4 = std::array<char, 3>{}; break;
        case 5: m.Opt.F5 = Kind::Beta; break;
        case 6: m.Opt.F6 = Flag::Clear; break;
        case 7: m.Opt.F7 = 0; break;
        case 8: m.Opt.F8 = -1; break;
        default: m.Wide.W0 = 0; break;
        }
        round_trip(m);
        CHECK(m != Optionals{});  // presence with a zero value differs from absence
    }
    round_trip(optionals_sample());
}

TEST(optionals_negative) {
    all_prefixes_truncated<Optionals>(kOptionalsGolden);
    Bytes empty{0xFE, 0x00, 0x00, 0x00, 0x00, 0x00};
    Bytes w = empty;
    w[2] = 0x02;  // bit 9: not defined
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadBitfield);
    w[2] = 0x80;  // bit 15
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadBitfield);
    w = empty;
    w[3] = 0x02;  // Wide bit 1
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadBitfield);
    w = empty;
    w[5] = 0x01;  // Wide bit 16 (third bitmap byte)
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadBitfield);
    w = empty;
    w[0] = 0xFD;
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadConstant);
    w = empty;
    w[1] = 0x80;  // F7 (8 bytes) present but only the 3-byte Wide bitmap follows
    CHECK_STATUS(decode_status<Optionals>(w), Status::Truncated);
    w = empty;
    w[1] = 0x20;  // F5 present: it reads the Wide bitmap bytes 00 00 as Kind 0, undefined
    CHECK_STATUS(decode_status<Optionals>(w), Status::BadEnum);
    Optionals bad;
    bad.Opt.F6 = static_cast<Flag>(2);
    Bytes out;
    CHECK_STATUS(Encoder::encode(bad, out), Status::BadEnum);
}

// ---------------------------------------------------------------- Rows

namespace {
Rows rows_sample() {
    Rows m;
    Rows::ItemsEntry a;
    a.Id = 1;
    a.Flag = Flag::Set;
    set_text(a.Code, "Q");
    Rows::ItemsEntry b;
    b.Id = 0xDEADBEEFu;
    b.Flag = Flag::Clear;
    set_text(b.Code, "ZZ");
    m.Items = {a, b};
    Rows::NotesEntry n;
    n.Value = std::numeric_limits<std::int16_t>::min();
    m.Notes = {n};
    return m;
}
const Bytes kRowsGolden = cat({
    {0xFF, 0xFE},                    // Kind constant Beta 0xFFFE (BE)
    {0x02, 0x00},                    // Items count 2 (uint16, LE override)
    {0x00, 0x00, 0x00, 0x01, 0x01, 0x51, 0x00},  // Id 1, Flag Set, Code "Q\0"
    {0xDE, 0xAD, 0xBE, 0xEF, 0x00, 0x5A, 0x5A},  // Id 0xDEADBEEF, Flag Clear, Code "ZZ"
    {0x01},                          // Notes count 1
    {0x80, 0x00},                    // Value -32768 (BE)
});
}  // namespace

TEST(rows_golden) {
    golden_check(rows_sample(), kRowsGolden);
    golden_check(Rows{}, Bytes{0xFF, 0xFE, 0x00, 0x00, 0x00});
}

TEST(rows_round_trip_limits) {
    Rows m;
    m.Notes.resize(Rows::kMaxNotes);
    m.Notes[2].Value = 77;
    m.Items.resize(Rows::kMaxItems);  // 65535 rows: largest uint16_t count
    for (std::size_t i = 0; i < m.Items.size(); ++i) {
        m.Items[i].Id = static_cast<std::uint32_t>(i * 2654435761u);
        m.Items[i].Flag = (i % 3 == 0) ? Flag::Set : Flag::Clear;
    }
    const Bytes wire = encode_ok(m);
    CHECK(wire.size() == 5 + 65535u * 7 + 3 * 2);
    CHECK(wire[2] == 0xFF && wire[3] == 0xFF);  // count 65535
    round_trip(m);
}

TEST(rows_negative) {
    all_prefixes_truncated<Rows>(kRowsGolden);
    Bytes w = kRowsGolden;
    w[18] = 4;  // Notes count above max_count 3
    CHECK_STATUS(decode_status<Rows>(w), Status::GroupTooLarge);
    w = kRowsGolden;
    w[2] = 0xFF;
    w[3] = 0xFF;  // 65535 items claimed with 17 bytes left: rejected before allocating
    CHECK_STATUS(decode_status<Rows>(w), Status::Truncated);
    w = kRowsGolden;
    w[8] = 0x02;  // Flag 2 undefined
    CHECK_STATUS(decode_status<Rows>(w), Status::BadEnum);
    w = kRowsGolden;
    w[1] = 0xFD;
    CHECK_STATUS(decode_status<Rows>(w), Status::BadConstant);

    Rows m = rows_sample();
    m.Notes.resize(4);
    Bytes out;
    CHECK_STATUS(Encoder::encode(m, out), Status::GroupTooLarge);
    m = rows_sample();
    m.Items.resize(65536);
    for (auto& it : m.Items) it.Flag = Flag::Set;
    CHECK_STATUS(Encoder::encode(m, out), Status::GroupTooLarge);
    m = rows_sample();
    m.Items[1].Flag = static_cast<Flag>(9);
    CHECK_STATUS(Encoder::encode(m, out), Status::BadEnum);
}

// ---------------------------------------------------------------- Framed (uint8 length)

TEST(framed_golden_and_limits) {
    Framed one;
    Framed::BlobsEntry e;
    set_text(e.Data, "hi");
    one.Blobs = {e};
    // 1 (Len) + 1 (count) + 50 = 52 = 0x34; Len counts itself.
    golden_check(one, cat({{0x34}, {0x01}, {0x68, 0x69}, zeros(48)}));
    golden_check(Framed{}, Bytes{0x02, 0x00});

    Framed five;
    five.Blobs.resize(5, e);
    const Bytes wire = encode_ok(five);
    CHECK(wire.size() == 252);
    CHECK(wire[0] == 252);
    round_trip(five);

    Framed six;
    six.Blobs.resize(6, e);  // 302 bytes: cannot be described by a uint8_t length
    Bytes out{1};
    CHECK_STATUS(Encoder::encode(six, out), Status::BadLength);
    CHECK(out.empty());

    CHECK_STATUS(decode_status<Framed>(Bytes{0x00, 0x00}), Status::BadLength);
    CHECK_STATUS(decode_status<Framed>(Bytes{0x01, 0x00}), Status::BadLength);
    CHECK_STATUS(decode_status<Framed>(Bytes{0x03, 0x00}), Status::Truncated);
    CHECK_STATUS(decode_status<Framed>(Bytes{0x03, 0x00, 0x00}), Status::BadLength);
    all_prefixes_truncated<Framed>(wire);
}

// ---------------------------------------------------------------- BigCounts (uint32/uint64 counts, 64-bit enum)

namespace {
BigCounts bigcounts_sample() {
    BigCounts m;
    m.E = Huge::Max;
    BigCounts::Group32Entry a;
    a.V = 0x10;
    BigCounts::Group32Entry b;
    b.V = 0x20;
    m.Group32 = {a, b};
    BigCounts::Group64Entry w;
    w.W = Huge::Small;
    m.Group64 = {w};
    return m;
}
const Bytes kBigCountsGolden = cat({
    {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF},  // E = Max 0xFFFFFFFFFFFFFFFF (BE)
    {0x00, 0x00, 0x00, 0x02},                          // Group32 count 2 (uint32 BE)
    {0x10}, {0x20},                                    //   V, V
    {0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00},  // Group64 count 1 (uint64, LE override)
    {0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01},  //   W = Small (BE)
});
constexpr std::size_t kGroup32CountOffset = 8;
constexpr std::size_t kGroup64CountOffset = 14;
}  // namespace

TEST(bigcounts_golden) {
    golden_check(bigcounts_sample(), kBigCountsGolden);
    CHECK(BigCounts::kMinWireSize == 20);
    CHECK(BigCounts::kMaxGroup32 == 0xFFFFFFFFull);
    CHECK(static_cast<std::uint64_t>(BigCounts::kMaxGroup64) == 0xFFFFFFFFFFFFFFFFull);
    round_trip(bigcounts_sample());
}

TEST(bigcounts_huge_counts_rejected_without_allocating) {
    // A decoder that trusted these counts would try to allocate ~4e9 or ~1.8e19
    // rows (bad_alloc / length_error) before discovering the input is short.
    Bytes w = kBigCountsGolden;
    for (std::size_t i = 0; i < 4; ++i) w[kGroup32CountOffset + i] = 0xFF;
    CHECK_STATUS(decode_status<BigCounts>(w), Status::Truncated);
    w = kBigCountsGolden;
    for (std::size_t i = 0; i < 8; ++i) w[kGroup64CountOffset + i] = 0xFF;
    CHECK_STATUS(decode_status<BigCounts>(w), Status::Truncated);
    w = kBigCountsGolden;
    w[kGroup64CountOffset + 7] = 0x80;  // 2^63 + 1 (LE): high byte set
    CHECK_STATUS(decode_status<BigCounts>(w), Status::Truncated);
    w = kBigCountsGolden;
    w[kGroup32CountOffset + 3] = 30;  // 30 rows claimed, only 18 bytes remain
    CHECK_STATUS(decode_status<BigCounts>(w), Status::Truncated);
    all_prefixes_truncated<BigCounts>(kBigCountsGolden);
}

TEST(bigcounts_64bit_enum_validation) {
    Bytes w = kBigCountsGolden;
    w[7] = 0xFE;  // E = 0xFFFFFFFFFFFFFFFE: undefined
    CHECK_STATUS(decode_status<BigCounts>(w), Status::BadEnum);
    w = kBigCountsGolden;
    w[0] = 0x00;  // E = 0x00FFFFFFFFFFFFFF: only the top byte differs from Max
    CHECK_STATUS(decode_status<BigCounts>(w), Status::BadEnum);
    w = kBigCountsGolden;
    w[22] = 0x01;  // Group64 row W = 0x0100000000000001
    CHECK_STATUS(decode_status<BigCounts>(w), Status::BadEnum);
}

// ---------------------------------------------------------------- length-field boundaries

namespace {
template <typename M>
M with_rows(std::size_t n) {
    M m;
    m.Bytes.resize(n);
    for (std::size_t i = 0; i < n; ++i) m.Bytes[i].B = static_cast<char>('a' + static_cast<int>(i % 26));
    return m;
}
template <typename M>
Bytes rows_wire(std::uint8_t len, std::size_t n) {  // hand-built: Len, count, payload
    Bytes w{len, static_cast<std::uint8_t>(n)};
    for (std::size_t i = 0; i < n; ++i) w.push_back(static_cast<std::uint8_t>('a' + i % 26));
    return w;
}
}  // namespace

TEST(length_boundary_includes_self) {
    // 253 rows: total 255 bytes, Len = 255 (largest value a uint8_t holds).
    const Edge ok = with_rows<Edge>(253);
    golden_check(ok, rows_wire<Edge>(0xFF, 253));
    // 252 rows: Len = 254.
    golden_check(with_rows<Edge>(252), rows_wire<Edge>(0xFE, 252));
    // 254 rows: 256 bytes, not representable.
    encode_fails_untouched(with_rows<Edge>(254), Status::BadLength);
    encode_fails_untouched(with_rows<Edge>(255), Status::BadLength);  // 257 bytes
    Bytes out{1};
    CHECK_STATUS(Encoder::encode(with_rows<Edge>(254), out), Status::BadLength);
    CHECK(out.empty());
}

TEST(length_boundary_excludes_self) {
    // 254 rows: total 256 bytes, Len = 255 counts everything after itself.
    golden_check(with_rows<EdgeX>(254), rows_wire<EdgeX>(0xFF, 254));
    golden_check(with_rows<EdgeX>(0), Bytes{0x01, 0x00});
    // 255 rows: Len would be 256.
    encode_fails_untouched(with_rows<EdgeX>(255), Status::BadLength);
    // Decoding at the boundary: frame of 255 after the length byte.
    Bytes w = rows_wire<EdgeX>(0xFF, 254);
    w.push_back(0x99);  // trailing byte outside the frame
    EdgeX m;
    std::size_t used = 0;
    CHECK_STATUS(Decoder::decode(w, m, &used), Status::Ok);
    CHECK(used == 256);
    CHECK(m == with_rows<EdgeX>(254));
}

// ---------------------------------------------------------------- encode failures leave the buffer untouched

TEST(encode_failures_write_nothing) {
    Framed six;
    six.Blobs.resize(6);
    encode_fails_untouched(six, Status::BadLength);

    encode_fails_untouched(Numbers{}, Status::BadEnum);  // scalar enum (Kind 0)
    Numbers n = numbers_sample();
    n.KindLittle = static_cast<Kind>(0x0103);
    encode_fails_untouched(n, Status::BadEnum);  // scalar enum after other fields

    Rows r = rows_sample();
    r.Items[1].Flag = static_cast<Flag>(9);
    encode_fails_untouched(r, Status::BadEnum);  // enum in a group row
    r = rows_sample();
    r.Notes.resize(4);
    encode_fails_untouched(r, Status::GroupTooLarge);  // above max_count
    r = rows_sample();
    r.Items.resize(65536);
    encode_fails_untouched(r, Status::GroupTooLarge);  // above uint16_t count

    Optionals o = optionals_sample();
    o.Opt.F5 = static_cast<Kind>(7);
    encode_fails_untouched(o, Status::BadEnum);  // optional enum
    o = optionals_sample();
    o.Opt.F6 = static_cast<Flag>(2);
    encode_fails_untouched(o, Status::BadEnum);

    BigCounts b = bigcounts_sample();
    b.E = static_cast<Huge>(2);
    encode_fails_untouched(b, Status::BadEnum);  // 64-bit scalar enum
    b = bigcounts_sample();
    b.Group64[0].W = static_cast<Huge>(0x8000000000000001ULL);
    encode_fails_untouched(b, Status::BadEnum);  // 64-bit enum in a row
}

// ---------------------------------------------------------------- fuzzing

namespace {
template <typename M>
bool fuzz_one(const Bytes& input, int& accepted) {
    M m;
    std::size_t used = 0;
    if (Decoder::decode(input, m, &used) != Status::Ok) return true;
    ++accepted;
    Bytes again;
    if (Encoder::encode(m, again) != Status::Ok) return false;
    return again == Bytes(input.begin(), input.begin() + static_cast<std::ptrdiff_t>(used));
}
}  // namespace

TEST(fuzz_mutated_inputs) {
    tu::Rng rng(0xFEA7u);
    const Bytes* seeds[] = {&kNumbersGolden, &kOptionalsGolden, &kRowsGolden, &kBigCountsGolden};
    int mismatches = 0;
    int accepted = 0;
    for (int i = 0; i < 30000; ++i) {
        Bytes in = *seeds[rng.below(4)];
        const std::size_t flips = 1 + rng.below(3);
        for (std::size_t k = 0; k < flips; ++k) in[rng.below(in.size())] = rng.byte();
        if (rng.below(4) == 0) in.resize(rng.below(in.size() + 1));
        if (!fuzz_one<Numbers>(in, accepted)) ++mismatches;
        if (!fuzz_one<Optionals>(in, accepted)) ++mismatches;
        if (!fuzz_one<Rows>(in, accepted)) ++mismatches;
        if (!fuzz_one<Framed>(in, accepted)) ++mismatches;
        if (!fuzz_one<BigCounts>(in, accepted)) ++mismatches;
        if (!fuzz_one<Edge>(in, accepted)) ++mismatches;
        if (!fuzz_one<EdgeX>(in, accepted)) ++mismatches;
    }
    std::printf("    fuzz: accepted %d mutated inputs, %d re-encode mismatches\n", accepted, mismatches);
    CHECK(mismatches == 0);
    CHECK(accepted > 0);
}

int main() { return tu::run_all("test_features (tests/schemas/features.yaml)"); }
