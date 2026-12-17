"""Unit tests for generator.py (schema validation, model, rendering, CLI).

Run from the repository root:  python -m unittest discover -s tests -v
"""

import copy
import io
import os
import sys
import tempfile
import unittest
from contextlib import redirect_stderr, redirect_stdout

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, ROOT)

import generator  # noqa: E402
from generator import SchemaError, load_schema, load_schema_file, render  # noqa: E402

SCHEMAS = os.path.join(ROOT, "tests", "schemas")


def minimal(**extra):
    """Smallest valid schema; keyword args are merged in at top level."""
    schema = {"messages": {"M": [{"name": "A", "type": "uint8_t"}]}}
    schema.update(extra)
    return schema


def with_fields(*fields, **extra):
    return minimal(messages={"M": list(fields)}, **extra)


class MainSchemaModelTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.model = load_schema_file(os.path.join(ROOT, "schema.yaml"))
        cls.msgs = {m.name: m for m in cls.model.messages}

    def test_top_level(self):
        self.assertEqual(self.model.namespace, "boe")
        self.assertEqual(self.model.endian, "little")
        self.assertEqual([m.name for m in self.model.messages], ["LoginRequest", "NewOrder", "Logout"])
        self.assertEqual([e.name for e in self.model.enums], ["MessageType", "Side", "TimeInForce"])

    def test_enum_forms(self):
        enums = {e.name: e for e in self.model.enums}
        self.assertEqual(enums["MessageType"].underlying, "uint8_t")  # short form default
        self.assertEqual(enums["TimeInForce"].underlying, "uint16_t")  # long form
        self.assertEqual([(v.name, v.value) for v in enums["Side"].values], [("Buy", 49), ("Sell", 50)])

    def test_header_prepended_to_every_message(self):
        for m in self.model.messages:
            self.assertEqual([f.name for f in m.fields[:3]], ["StartOfMessage", "MessageLength", "MessageType"])
            self.assertIs(m.length_field, m.fields[1])
            self.assertEqual(m.length_offset, 2)
            self.assertTrue(m.length_field.includes_self)

    def test_min_sizes_hand_computed(self):
        # SOM 2 + length 2 + type 1 + seq 4 = 9 bytes of header-ish prefix.
        self.assertEqual(self.msgs["LoginRequest"].min_size, 9 + 10 + 10)
        self.assertEqual(self.msgs["NewOrder"].min_size, 9 + 20 + 1 + 1)  # ClOrdID, bitmap, count
        self.assertEqual(self.msgs["Logout"].min_size, 9 + 10)
        self.assertTrue(self.msgs["LoginRequest"].is_fixed_size)
        self.assertFalse(self.msgs["NewOrder"].is_fixed_size)

    def test_constants_resolved(self):
        f = {x.name: x for x in self.msgs["LoginRequest"].fields}
        self.assertEqual(f["StartOfMessage"].constant_int, 0xBABA)
        self.assertEqual(f["MessageType"].constant_int, 76)
        n = {x.name: x for x in self.msgs["NewOrder"].fields}
        self.assertTrue(n["MessageType"].is_enum)
        self.assertEqual(n["MessageType"].constant, "::boe::MessageType::NewOrder")

    def test_bitfield_and_group(self):
        n = {x.name: x for x in self.msgs["NewOrder"].fields}
        bf = n["OptionalFields"]
        self.assertEqual(bf.kind, "bitfield")
        self.assertEqual(bf.bitmap_bytes, 1)
        self.assertEqual([s.name for s in bf.sub_fields], ["Price", "ExpireTime", "TimeInForce", "Account"])
        self.assertEqual([s.size for s in bf.sub_fields], [8, 4, 2, 4])
        g = n["Instruments"]
        self.assertEqual(g.kind, "group")
        self.assertEqual(g.row_size, 1 + 8 + 4)
        self.assertEqual(g.count_max, 10)
        self.assertTrue(g.has_max_count)
        self.assertTrue(all(f.after_length for f in self.msgs["NewOrder"].fields[2:]))
        self.assertFalse(self.msgs["NewOrder"].fields[0].after_length)


class FeatureSchemaModelTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.model = load_schema_file(os.path.join(SCHEMAS, "features.yaml"))
        cls.msgs = {m.name: m for m in cls.model.messages}

    def test_endianness(self):
        self.assertEqual(self.model.endian, "big")
        f = {x.name: x for x in self.msgs["Numbers"].fields}
        self.assertEqual(f["U32"].endian, "big")
        self.assertEqual(f["LittleU32"].endian, "little")
        self.assertEqual(f["KindLittle"].endian, "little")
        self.assertEqual(f["Size"].endian, "big")
        self.assertFalse(f["Size"].includes_self)

    def test_sizes(self):
        self.assertEqual(self.msgs["Numbers"].min_size, 50)
        self.assertEqual(self.msgs["Numbers"].length_offset, 5)
        o = {x.name: x for x in self.msgs["Optionals"].fields}
        self.assertEqual(o["Opt"].bitmap_bytes, 2)   # 9 fields -> 2 bytes
        self.assertEqual(o["Wide"].bitmap_bytes, 3)  # explicit bytes: 3
        self.assertEqual(self.msgs["Optionals"].min_size, 1 + 2 + 3)
        r = {x.name: x for x in self.msgs["Rows"].fields}
        self.assertEqual(r["Items"].count_max, 65535)
        self.assertFalse(r["Items"].has_max_count)
        self.assertEqual(r["Items"].row_size, 4 + 1 + 2)
        self.assertEqual(r["Notes"].count_max, 3)

    def test_constant_literals(self):
        f = {x.name: x for x in self.msgs["Numbers"].fields}
        self.assertEqual(f["Tag"].constant_int, ord("N"))
        self.assertEqual(f["Magic"].constant_int, 0xCAFEF00D)
        v = self.msgs["Optionals"].fields[0]
        self.assertEqual(v.constant_int, -2)


class LegacySchemaTest(unittest.TestCase):
    def test_original_schema_still_accepted(self):
        model = load_schema_file(os.path.join(SCHEMAS, "legacy.yaml"))
        self.assertEqual(model.namespace, "")
        self.assertEqual(model.ns_prefix, "::")
        msgs = {m.name: m for m in model.messages}
        self.assertEqual(msgs["LoginRequest"].min_size, 21)
        self.assertEqual(msgs["NewOrder"].min_size, 1 + 20 + 1 + 1)
        self.assertIsNone(msgs["NewOrder"].length_field)


class IntLiteralTest(unittest.TestCase):
    def test_literals(self):
        self.assertEqual(generator.int_literal("uint8_t", 255), "std::uint8_t{255ULL}")
        self.assertEqual(generator.int_literal("int8_t", -128), "std::int8_t{-127LL - 1LL}")
        self.assertEqual(generator.int_literal("int64_t", -(2 ** 63)),
                         "std::int64_t{-9223372036854775807LL - 1LL}")
        self.assertEqual(generator.int_literal("int32_t", -5), "std::int32_t{-5LL}")
        self.assertEqual(generator.int_literal("uint64_t", 2 ** 64 - 1), "std::uint64_t{18446744073709551615ULL}")


class ValidValueFormsTest(unittest.TestCase):
    def test_value_forms(self):
        schema = with_fields(
            {"name": "A", "type": "uint16_t", "value": 0x1234},
            {"name": "B", "type": "char", "value": "x"},
            {"name": "C", "type": "char", "value": 65},
            {"name": "D", "type": "int8_t", "value": "constants.K"},
            {"name": "E", "type": "E", "value": "enums.E.Two"},
            {"name": "F", "type": "uint32_t", "value": "enums.E.Two"},
            enums={"E": {"One": 1, "Two": 2}},
            constants={"K": {"type": "int8_t", "value": -7}},
        )
        m = load_schema(schema).messages[0]
        self.assertEqual([f.constant_int for f in m.fields], [0x1234, ord("x"), 65, -7, 2, 2])
        self.assertEqual(m.fields[4].constant, "::E::Two")

    def test_endian_override_on_group_count_only(self):
        schema = with_fields({"name": "G", "type": "group", "count": "uint16_t", "endian": "big",
                              "fields": [{"name": "X", "type": "uint16_t"}]})
        g = load_schema(schema).messages[0].fields[0]
        self.assertEqual(g.endian, "big")
        self.assertEqual(g.sub_fields[0].endian, "little")


class SchemaErrorTest(unittest.TestCase):
    """Each case: (description, schema, substring expected in the error message)."""

    CASES = [
        ("top level not a mapping", [1, 2], "top level must be a mapping"),
        ("unknown top-level key", minimal(bogus=1), "unknown key(s) bogus"),
        ("bad global endian", minimal(endian="middle"), "endian must be"),
        ("bad namespace", minimal(namespace="1abc"), "not a valid C++ identifier"),
        ("no messages", {"messages": {}}, "messages: must be a non-empty mapping"),
        ("message not a list", {"messages": {"M": {"name": "A"}}}, "must be a list of fields"),
        ("empty message", {"messages": {"M": []}}, "message has no fields"),
        ("field missing type", with_fields({"name": "A"}), "needs 'name' and 'type'"),
        ("unknown type", with_fields({"name": "A", "type": "float"}), "unknown type 'float'"),
        ("unknown field key", with_fields({"name": "A", "type": "uint8_t", "size": 3}), "unknown key(s) size"),
        ("keyword field name", with_fields({"name": "class", "type": "uint8_t"}), "is a C++ keyword"),
        ("reserved identifier", with_fields({"name": "_Bad", "type": "uint8_t"}), "reserved C++ identifier"),
        ("invalid identifier", with_fields({"name": "a-b", "type": "uint8_t"}), "not a valid C++ identifier"),
        ("duplicate field", with_fields({"name": "A", "type": "uint8_t"}, {"name": "A", "type": "uint16_t"}),
         "duplicate field name 'A'"),
        ("field named like message", {"messages": {"M": [{"name": "M", "type": "uint8_t"}]}},
         "may not share the message's name"),
        ("message name reserved", {"messages": {"Status": [{"name": "A", "type": "uint8_t"}]}},
         "reserved by the generated code"),
        ("message vs enum clash", minimal(enums={"M": {"X": 1}}), "already used by enum"),
        ("char[0]", with_fields({"name": "A", "type": "char[0]"}), "must be >= 1"),
        ("char array constant", with_fields({"name": "A", "type": "char[2]", "value": 1}),
         "cannot have a constant"),
        ("endian on char", with_fields({"name": "A", "type": "char", "endian": "big"}), "does not apply to char"),
        ("bad field endian", with_fields({"name": "A", "type": "uint16_t", "endian": "BE"}), "endian must be"),
        ("constant out of range", with_fields({"name": "A", "type": "uint8_t", "value": 256}),
         "does not fit in uint8_t"),
        ("negative into unsigned", with_fields({"name": "A", "type": "uint16_t", "value": -1}),
         "does not fit in uint16_t"),
        ("bool constant", with_fields({"name": "A", "type": "uint8_t", "value": True}), "expected an integer"),
        ("unknown enum ref", with_fields({"name": "A", "type": "uint8_t", "value": "enums.Nope.X"}),
         "unknown enum reference"),
        ("unknown enum value", with_fields({"name": "A", "type": "uint8_t", "value": "enums.E.Nope"},
                                           enums={"E": {"X": 1}}), "has no value 'Nope'"),
        ("unknown constant ref", with_fields({"name": "A", "type": "uint8_t", "value": "constants.Q"}),
         "unknown constant reference"),
        ("enum field with int value", with_fields({"name": "A", "type": "E", "value": 1}, enums={"E": {"X": 1}}),
         "needs an enums.E.X value"),
        ("enum field with other enum", with_fields({"name": "A", "type": "E", "value": "enums.F.Y"},
                                                   enums={"E": {"X": 1}, "F": {"Y": 1}}),
         "but value is from F"),
        ("enum ref out of field range", with_fields(
            {"name": "A", "type": "uint8_t", "value": "enums.E.Big"},
            enums={"E": {"type": "uint16_t", "values": {"Big": 300}}}), "does not fit in uint8_t"),
        ("non-ASCII char constant", with_fields({"name": "A", "type": "char", "value": 200}), "ASCII"),
        ("duplicate enum value", minimal(enums={"E": {"A": 1, "B": 1}}), "duplicates enums.E.A"),
        ("enum value out of range", minimal(enums={"E": {"A": 256}}), "does not fit in uint8_t"),
        ("enum bad underlying", minimal(enums={"E": {"type": "char", "values": {"A": 1}}}),
         "underlying type must be an integer type"),
        ("enum empty", minimal(enums={"E": {}}), "must be a non-empty mapping"),
        ("enum YAML boolean key", minimal(enums={"E": {True: 1}}), "not a valid C++ identifier"),
        ("constant bad type", minimal(constants={"K": {"type": "char", "value": 1}}), "integer type"),
        ("constant missing value", minimal(constants={"K": {"type": "uint8_t"}}), "missing 'value'"),
        ("constant out of range", minimal(constants={"K": {"type": "int8_t", "value": 128}}), "does not fit"),
        ("length signed", with_fields({"name": "L", "type": "length", "encoding": "int16_t"}),
         "unsigned integer type"),
        ("length includes_self not bool", with_fields({"name": "L", "type": "length", "includes_self": "yes"}),
         "includes_self must be true or false"),
        ("two length fields", with_fields({"name": "L", "type": "length"}, {"name": "K", "type": "length"}),
         "at most one length field"),
        ("variable field before length", with_fields(
            {"name": "G", "type": "group", "fields": [{"name": "X", "type": "uint8_t"}]},
            {"name": "L", "type": "length"}), "before the length field must be fixed-size"),
        ("bitfield empty", with_fields({"name": "B", "type": "bitfield", "fields": []}), "non-empty list"),
        ("bitfield too few bytes", with_fields({"name": "B", "type": "bitfield", "bytes": 1,
                                                "fields": [{"name": f"F{i}", "type": "uint8_t"} for i in range(9)]}),
         "need at least 2 bitmap byte(s)"),
        ("bitfield too many bytes", with_fields({"name": "B", "type": "bitfield", "bytes": 9,
                                                 "fields": [{"name": "F", "type": "uint8_t"}]}),
         "at most 8 bitmap bytes"),
        ("bitfield with constant", with_fields({"name": "B", "type": "bitfield",
                                                "fields": [{"name": "F", "type": "uint8_t", "value": 1}]}),
         "only allowed at message level"),
        ("bitfield duplicate member", with_fields({"name": "B", "type": "bitfield",
                                                   "fields": [{"name": "F", "type": "uint8_t"},
                                                              {"name": "F", "type": "uint8_t"}]}),
         "duplicate field name 'F'"),
        ("group signed count", with_fields({"name": "G", "type": "group", "count": "int8_t",
                                            "fields": [{"name": "X", "type": "uint8_t"}]}),
         "unsigned integer type"),
        ("group max_count too big", with_fields({"name": "G", "type": "group", "count": "uint8_t",
                                                 "max_count": 256, "fields": [{"name": "X", "type": "uint8_t"}]}),
         "must be within [0, 255]"),
        ("nested group", with_fields({"name": "G", "type": "group", "fields": [
            {"name": "H", "type": "group", "fields": [{"name": "X", "type": "uint8_t"}]}]}),
         "not allowed inside a group"),
        ("bitfield in group", with_fields({"name": "G", "type": "group", "fields": [
            {"name": "B", "type": "bitfield", "fields": [{"name": "X", "type": "uint8_t"}]}]}),
         "not allowed inside a group"),
        ("length in bitfield", with_fields({"name": "B", "type": "bitfield", "fields": [
            {"name": "L", "type": "length"}]}), "not allowed inside a bitfield"),
        ("generated type collision", with_fields(
            {"name": "G", "type": "group", "fields": [{"name": "X", "type": "uint8_t"}]},
            {"name": "GEntry", "type": "uint8_t"}), "collides with a field name"),
        ("header not a list", minimal(header={"name": "A"}), "header: must be a list"),
        # Names that would make the generated code fail to compile (or be UB).
        ("field named kMinWireSize", with_fields({"name": "kMinWireSize", "type": "uint8_t"}),
         "reserved for a generated static member"),
        ("field named kFixedWireSize", with_fields({"name": "kFixedWireSize", "type": "uint8_t"}),
         "reserved for a generated static member"),
        ("bitfield member named kMinWireSize", with_fields({"name": "B", "type": "bitfield", "fields": [
            {"name": "kMinWireSize", "type": "uint8_t"}]}), "reserved for a generated static member"),
        ("field named kMax<Group>", with_fields(
            {"name": "Rows", "type": "group", "fields": [{"name": "X", "type": "uint8_t"}]},
            {"name": "kMaxRows", "type": "uint8_t"}), "'kMaxRows' is reserved for group 'Rows'"),
        ("message named constants", minimal(constants={"K": {"type": "uint8_t", "value": 1}},
                                            messages={"constants": [{"name": "A", "type": "uint8_t"}]}),
         "reserved by the generated code"),
        ("enum named constants", minimal(enums={"constants": {"X": 1}}), "reserved by the generated code"),
        ("namespace std", minimal(namespace="std"), "'std' may not be used"),
        ("nested namespace std", minimal(namespace="a::std"), "'std' may not be used"),
        ("field named std", with_fields({"name": "std", "type": "uint8_t"}), "would hide namespace std"),
        ("group member named std", with_fields({"name": "G", "type": "group", "fields": [
            {"name": "std", "type": "uint8_t"}]}), "would hide namespace std"),
        ("group member named like its struct", with_fields({"name": "G", "type": "group", "fields": [
            {"name": "GEntry", "type": "uint8_t"}]}), "may not share the name of its generated struct"),
        ("header duplicates message field", minimal(header=[{"name": "A", "type": "uint8_t"}]),
         "duplicate field name 'A'"),
    ]

    def test_cases(self):
        for desc, schema, expected in self.CASES:
            with self.subTest(desc):
                with self.assertRaises(SchemaError) as ctx:
                    load_schema(copy.deepcopy(schema))
                self.assertIn(expected, str(ctx.exception))

    def test_invalid_yaml_file(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = os.path.join(tmp, "bad.yaml")
            with open(path, "w") as fh:
                fh.write("messages: {M: [ {name: A, type: char[2]} ]}\n")  # unquoted [ breaks flow style
            with self.assertRaises(SchemaError) as ctx:
                load_schema_file(path)
            self.assertIn("invalid YAML", str(ctx.exception))


class RenderTest(unittest.TestCase):
    def test_committed_headers_are_up_to_date(self):
        """The checked-in Msgs.h/Encoder.h/Decoder.h must equal a fresh render of schema.yaml."""
        files = render(load_schema_file(os.path.join(ROOT, "schema.yaml")))
        for name, text in files.items():
            with open(os.path.join(ROOT, name), "r", encoding="utf-8", newline="") as fh:
                self.assertEqual(fh.read(), text, f"{name} is stale: run python generator.py")

    def test_deterministic(self):
        path = os.path.join(SCHEMAS, "features.yaml")
        self.assertEqual(render(load_schema_file(path)), render(load_schema_file(path)))

    def test_output_hygiene(self):
        for schema in ("schema.yaml", "tests/schemas/features.yaml", "tests/schemas/legacy.yaml"):
            files = render(load_schema_file(os.path.join(ROOT, schema)))
            for name, text in files.items():
                with self.subTest(schema=schema, file=name):
                    self.assertTrue(text.startswith("// GENERATED by generator.py"))
                    self.assertIn("#pragma once", text)
                    self.assertNotIn("\n\n\n", text)
                    self.assertTrue(all(line == line.rstrip() for line in text.splitlines()))
                    self.assertNotIn("{{", text)
                    self.assertNotIn("{%", text)

    def test_endianness_reaches_generated_code(self):
        files = render(load_schema_file(os.path.join(SCHEMAS, "features.yaml")))
        enc = files["Encoder.h"]
        self.assertIn("w.put<std::uint32_t>(detail::to_wire<std::uint32_t>(msg.U32), true);", enc)
        self.assertIn("w.put<std::uint32_t>(detail::to_wire<std::uint32_t>(msg.LittleU32), false);", enc)
        dec = files["Decoder.h"]
        self.assertIn("if (!r.get<std::uint16_t>(raw, false)) return Status::BadLength;", dec)  # LittleI16

    def test_namespace_wrapping(self):
        files = render(load_schema(minimal(namespace="a::b")))
        self.assertIn("namespace a::b {", files["Msgs.h"])
        self.assertIn("}  // namespace a::b", files["Decoder.h"])
        files = render(load_schema(minimal()))
        self.assertNotIn("namespace  {", files["Msgs.h"])
        self.assertIn("static Status decode(const std::uint8_t* buf, std::size_t len, ::M& msg", files["Decoder.h"])


class CliTest(unittest.TestCase):
    def test_generates_files(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "gen")
            with redirect_stdout(io.StringIO()):
                rc = generator.main(["--schema", os.path.join(SCHEMAS, "features.yaml"), "--out-dir", out])
            self.assertEqual(rc, 0)
            self.assertEqual(sorted(os.listdir(out)), ["Decoder.h", "Encoder.h", "Msgs.h"])
            # A second run with unchanged input leaves the files untouched.
            before = {n: os.stat(os.path.join(out, n)).st_mtime_ns for n in os.listdir(out)}
            with redirect_stdout(io.StringIO()):
                generator.main(["--schema", os.path.join(SCHEMAS, "features.yaml"), "--out-dir", out])
            after = {n: os.stat(os.path.join(out, n)).st_mtime_ns for n in os.listdir(out)}
            self.assertEqual(before, after)

    def test_missing_schema_file_is_a_clean_error(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, "gen")
            err = io.StringIO()
            with redirect_stderr(err):
                rc = generator.main(["--schema", os.path.join(tmp, "nope.yaml"), "--out-dir", out])
            self.assertEqual(rc, 2)
            self.assertIn("cannot read schema", err.getvalue())
            self.assertNotIn("Traceback", err.getvalue())
            self.assertFalse(os.path.exists(out))

    def test_missing_schema_file_via_subprocess(self):
        import subprocess
        with tempfile.TemporaryDirectory() as tmp:
            r = subprocess.run([sys.executable, os.path.join(ROOT, "generator.py"), "--schema",
                                os.path.join(tmp, "nope.yaml"), "--out-dir", tmp],
                               stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
            self.assertEqual(r.returncode, 2)
            self.assertIn("cannot read schema", r.stderr)
            self.assertNotIn("Traceback", r.stderr)

    def test_schema_error_exit_code_and_no_output(self):
        with tempfile.TemporaryDirectory() as tmp:
            bad = os.path.join(tmp, "bad.yaml")
            with open(bad, "w") as fh:
                fh.write("messages:\n  M:\n    - {name: A, type: float}\n")
            out = os.path.join(tmp, "gen")
            err = io.StringIO()
            with redirect_stderr(err):
                rc = generator.main(["--schema", bad, "--out-dir", out])
            self.assertEqual(rc, 2)
            self.assertIn("unknown type 'float'", err.getvalue())
            self.assertFalse(os.path.exists(out))


if __name__ == "__main__":
    unittest.main()
