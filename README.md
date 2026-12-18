# Binary message codec generator (YAML -> C++17)

`generator.py` reads a YAML schema that describes a binary message protocol
(BOE style: fixed fields, constants, a length field, optional fields selected
by a presence bitmap, repeating groups) and uses Jinja2 templates to generate
three C++17 headers. There is no runtime library.

| File        | Contents |
|-------------|----------|
| `Msgs.h`    | `Status`, enums (`is_valid`, `to_string`), `constants::`, one struct per message, `operator==`/`!=`, `set_text`/`get_text` |
| `Encoder.h` | `Encoder::encoded_size(msg)` and `Encoder::encode(msg, ...)` for every message |
| `Decoder.h` | `Decoder::decode(bytes, len, msg, &consumed)` for every message |

`schema.yaml` is the example protocol (namespace `boe`). The generated headers
for it are committed at the repository root. A unit test fails if they no
longer match the schema and templates.

## Quick start

```sh
python -m venv .venv
.venv/Scripts/python -m pip install -r requirements.txt   # Linux/macOS: .venv/bin/python
.venv/Scripts/python generator.py                          # regenerates ./Msgs.h ./Encoder.h ./Decoder.h
.venv/Scripts/python generator.py --schema my.yaml --out-dir gen/   # any schema, any directory
```

Exit codes: 0 on success, 2 on a schema error. The error message names the
offending element, e.g. `messages.M[0] (A): unknown type 'float'`. If there is
an error, nothing is written. Files whose content has not changed are left
untouched.

```cpp
#include "Encoder.h"
#include "Decoder.h"

boe::NewOrder order;
order.SequenceNumber = 42;
boe::set_text(order.ClOrdID, "ORD-1");
order.OptionalFields.Price = 1'000'000;                 // std::optional: set = present
order.Instruments.push_back({boe::Side::Buy, {}, 100});
boe::set_text(order.Instruments[0].Symbol, "AAPL");

std::vector<std::uint8_t> wire;
if (boe::Encoder::encode(order, wire) != boe::Status::Ok) { /* ... */ }

boe::NewOrder back;
std::size_t used = 0;
boe::Status s = boe::Decoder::decode(wire.data(), wire.size(), back, &used);
// s == Status::Ok, back == order, used == wire.size()
```

## Build and test

Requirements: CMake >= 3.16, a C++17 compiler, and Python 3 with PyYAML and
Jinja2.

```sh
cmake -S . -B build -DPython3_EXECUTABLE=$PWD/.venv/Scripts/python.exe   # add -G "MinGW Makefiles" for MinGW
cmake --build build
ctest --test-dir build --output-on-failure --no-tests=error
```

The build regenerates headers from three schemas into `build/generated/<name>/`.
A schema, template or `generator.py` change triggers regeneration. All code
compiles with `-Wall -Wextra -Wpedantic -Werror -Wshadow -Wconversion
-Wsign-conversion -Wold-style-cast -Wcast-qual`, plus `-Wuseless-cast
-Wduplicated-cond -Wlogical-op` on GCC (`/W4 /WX` on MSVC).

| CTest name        | What it runs |
|-------------------|--------------|
| `cpp_codec`       | `tests/test_codec.cpp` against `schema.yaml` |
| `cpp_features`    | `tests/test_features.cpp` against `tests/schemas/features.yaml` (big endian, signed ints, per-field endian, excluded-self length, 2- and 3-byte bitmaps, uint16/uint32/uint64 counts, 64-bit enum, uint8 length exactly at 255/256/257) |
| `cpp_legacy`      | `tests/test_legacy.cpp` against `tests/schemas/legacy.yaml` (the original schema, unchanged; covers the scenarios of the original `test.cpp`) |
| `python_generator`| `python -m unittest discover -s tests` (schema validation, model, rendering, CLI, committed headers up to date) |

The build also compiles each generated header on its own (the
`header_check_*` targets), so missing includes cause a build failure.

The C++ suites contain:
- **Golden tests.** The expected bytes are written out by hand from the
  schema and annotated field by field. They are never taken from the encoder.
  Each golden test checks encode == golden, decode(golden) == expected
  object, and size.
- **Round trips** for every message, including min/max values of every
  integer type, each optional field on its own, and maximum group sizes.
- **Negative tests:** every strict prefix of every golden message is
  rejected as `Truncated`. They also cover bad constants, wrong message type,
  bad/short/long length fields, undefined enum values, undefined bitmap bits,
  group counts above `max_count` or larger than the input, an encode
  `BufferTooSmall` check for every undersized capacity (the buffer must stay
  untouched), and invalid enums or too many rows on encode.
- **Fuzzing** with a deterministic PRNG over random and mutated inputs. The
  decoder must never crash, and every accepted input must re-encode to exactly
  the bytes it consumed.

`verification/mutation_check.py` injects realistic bugs into copies of the
generator and templates (byte order, bitmap numbering, length arithmetic,
missing validation, ...). It then checks that the test suites fail for each
one. `verification/run_all.sh` reruns everything (configure, build, CTest,
unit tests, mutation check) and writes the logs in `verification/logs/`, with
absolute paths replaced by `<repo>`, `<build>` and `<home>`.

## Schema format reference

```yaml
namespace: boe          # optional C++ namespace (may be nested: a::b). Default: global namespace
endian: little          # default byte order for multi-byte integers: little | big. Default: little

constants:              # optional; emitted as constants::<Name>
  StartOfMessage: {type: uint16_t, value: 0xBABA}

enums:                  # optional; emitted as `enum class`
  Side: {Buy: 49, Sell: 50}              # short form, underlying type uint8_t
  TimeInForce:                           # long form
    type: uint16_t                       # any integer type
    values: {Day: 0, IOC: 3}

header:                 # optional list of fields prepended to every message
  - {name: StartOfMessage, type: uint16_t, value: constants.StartOfMessage}
  - {name: MessageLength, type: length, encoding: uint16_t, includes_self: true}

messages:               # required; each message is an ordered list of fields
  NewOrder:
    - {name: MessageType, type: MessageType, value: enums.MessageType.NewOrder}
    - {name: ClOrdID, type: "char[20]"}
    ...
```

### Field types

| `type` | Wire format | C++ member |
|--------|-------------|------------|
| `uint8_t` `uint16_t` `uint32_t` `uint64_t` `int8_t` `int16_t` `int32_t` `int64_t` | 1/2/4/8 bytes, two's complement, byte order from `endian` | `std::<type>` |
| `char` | 1 byte | `char` |
| `char[N]` | exactly N bytes, NUL padded (use `set_text`/`get_text`). Quote it in YAML flow style: `"char[8]"` | `std::array<char, N>` |
| *EnumName* | the enum's underlying integer; the decoder rejects undefined values (`BadEnum`) | the `enum class` |
| `length` | unsigned integer holding the message length (see below) | not stored; computed |
| `bitfield` | presence bitmap followed by the present optional fields, in declaration order | nested `<Name>Bits` struct of `std::optional<T>` |
| `group` | element count followed by that many rows | `std::vector<<Name>Entry>` |

### Field keys

| Key | Applies to | Meaning |
|-----|-----------|---------|
| `name` | all | C++ identifier, unique within its message/bitfield/group |
| `type` | all | see above |
| `value` | scalar fields at message level | Fixed value. Accepts an integer, a one-character string for `char`, `enums.E.V` or `constants.C`. Becomes a `static constexpr` member. The encoder writes it and the decoder checks it (`BadConstant`) |
| `endian` | integer, enum, `length`, `group` (count only) | overrides the global byte order for this field |
| `encoding` | `length` | unsigned integer type, default `uint16_t` |
| `includes_self` | `length` | `true`: the value counts from the first byte of the length field to the end of the message. `false` (default): it counts from the byte after the field |
| `fields` | `bitfield`, `group` | member fields: integers, `char`, `char[N]` or enums (no constants, nesting, length fields) |
| `bytes` | `bitfield` | Bitmap size, 1-8. Default `ceil(fields/8)` |
| `count` | `group` | unsigned integer type of the row count, default `uint8_t` |
| `max_count` | `group` | Optional upper limit on rows, enforced on both encode and decode (`GroupTooLarge`) |
| `doc` | all | emitted as a comment |

### Wire rules

- Fields are encoded in declaration order with no padding or alignment.
- **Bitmap**: field *i* of a bitfield is bit `i % 8` (LSB first) of bitmap
  byte `i / 8`. Bitmap bytes are written in order, regardless of `endian`.
  Bits that no field is assigned to must be 0 (`BadBitfield`).
- **Length field**: at most one per message. Every field before it must be
  fixed-size, so its offset is known. The decoder bounds the rest of the
  message by it: a length that runs past the input gives `Truncated`, and
  contents that over- or under-run the declared length give `BadLength`. The
  encoder returns `BadLength` if the message is too long for `encoding`.
- **Groups**: rows are fixed-size. Before allocating, the decoder rejects
  counts that the remaining input cannot hold, so a corrupt count cannot
  cause a large allocation.

### Validation

The generator rejects the following: unknown keys or types, invalid or
reserved identifiers and C++ keywords, duplicate names (including
message/enum clashes and generated nested type names), values out of range
for their type, unknown or mismatched `enums.`/`constants.` references,
duplicate enum values, signed `length`/`count` types, `max_count` above the
count type's range, too few or more than 8 bitmap bytes, nested groups and
bitfields, constants inside bitfields or groups, more than one length field,
and variable-size fields before the length field. It also rejects names
that the generated code needs for itself. Those are: messages or enums named
`Status`, `Encoder`, `Decoder`, `detail`, `constants`, `std`, `to_string`,
`is_valid`, `set_text` or `get_text`; fields named `kMinWireSize`,
`kFixedWireSize` or `kMax<Group>` (for a group in the same message); any
member named `std`; a group or bitfield member named like its generated
struct (`<Name>Entry` / `<Name>Bits`); and a `std` namespace component. A
missing or unreadable schema file is also reported as an error, with exit
code 2. YAML pitfall: unquoted
`On`/`Off`/`Yes`/`No` keys are YAML 1.1 booleans; the generator reports them
as invalid identifiers.

## Generated API

```cpp
enum class Status { Ok, BufferTooSmall, Truncated, BadConstant, BadEnum, BadBitfield, BadLength, GroupTooLarge };

struct Encoder {
    static std::size_t encoded_size(const Msg&) noexcept;            // exact output size
    static Status encode(const Msg&, std::uint8_t* buf, std::size_t cap, std::size_t& written) noexcept;
    static Status encode(const Msg&, std::vector<std::uint8_t>& out);
};
struct Decoder {
    static Status decode(const std::uint8_t* buf, std::size_t len, Msg&, std::size_t* consumed = nullptr);
    static Status decode(const std::vector<std::uint8_t>&, Msg&, std::size_t* consumed = nullptr);
};
```

Each message struct also has `kMinWireSize`, `kFixedWireSize` and, for each
group, `kMax<Group>`.

## Design notes

- **Byte order is explicit.** Integers are assembled with shifts, never with
  `memcpy` of host integers, so the output does not depend on the host's
  byte order. Signed values and enums are converted through their unsigned
  twin (`detail::to_wire` / `detail::from_wire`).
- **Encode is all or nothing.** Enum validity and group limits are checked,
  and `encoded_size` is compared with the capacity, before anything is
  written. On error the output buffer is unchanged.
- **Decode is bounds-checked everywhere.** All reads go through
  `detail::Reader`, which fails instead of reading past the end. `msg` is
  reset first. Trailing bytes after a message are allowed, and `consumed`
  reports the message size so that framed streams can be walked. On error,
  `msg` holds valid but unspecified values.
- **Canonical encoding.** Because the decoder rejects anything the encoder
  would never produce, any accepted input re-encodes to the same bytes. The
  fuzz tests check this.
- **Two stages.** `generator.py` validates the YAML into a typed model
  (dataclasses with sizes, offsets and resolved constants). The templates
  only lay out code. Jinja runs with `StrictUndefined`, so a template typo
  is an error, not silent empty output.

## Changes from the original prototype

The original commit had: a generator with no validation; `memcpy` of host
integers (host byte order); `memset` on structs holding `std::vector`; no
length fields or endianness; and a test that did not compile with
`-Wall -Wextra -Werror` and accepted corrupt input
(`verification/logs/00_baseline_original.txt`). The original schema is still
accepted unchanged (`tests/schemas/legacy.yaml`). The generated API changed:
constant fields are now `static constexpr`, text fields are `std::array`,
optional fields are `std::optional`, and group vectors are named after the
group (`Instruments` instead of `Instruments_rows`). The committed Linux
`test_runner` binary is no longer tracked.
