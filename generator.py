#!/usr/bin/env python3
"""YAML-schema-driven C++17 binary message codec generator.

Reads a schema (see README.md, "Schema format reference"), validates it into
an intermediate model, and renders three headers with Jinja2:

    Msgs.h     - enums, constants, message structs, Status, text helpers
    Encoder.h  - Encoder::encoded_size / Encoder::encode overloads
    Decoder.h  - Decoder::decode overloads

Usage:
    python generator.py [--schema schema.yaml] [--out-dir .] [--templates DIR]

Every schema problem is reported as a SchemaError naming the offending
element; nothing is generated in that case.
"""

from __future__ import annotations

import argparse
import os
import re
import sys
from dataclasses import dataclass, field as dc_field
from typing import Any, Dict, List, Optional

import yaml
from jinja2 import Environment, FileSystemLoader, StrictUndefined

HERE = os.path.dirname(os.path.abspath(__file__))
TEMPLATE_NAMES = ("Msgs.h", "Encoder.h", "Decoder.h")

# name -> (wire size in bytes, signed)
INT_TYPES: Dict[str, tuple] = {
    "uint8_t": (1, False),
    "uint16_t": (2, False),
    "uint32_t": (4, False),
    "uint64_t": (8, False),
    "int8_t": (1, True),
    "int16_t": (2, True),
    "int32_t": (4, True),
    "int64_t": (8, True),
}
UNSIGNED_OF = {
    "uint8_t": "uint8_t", "uint16_t": "uint16_t", "uint32_t": "uint32_t", "uint64_t": "uint64_t",
    "int8_t": "uint8_t", "int16_t": "uint16_t", "int32_t": "uint32_t", "int64_t": "uint64_t",
}
ENDIANS = ("little", "big")
CHAR_ARRAY_RE = re.compile(r"^char\[\s*(\d+)\s*\]$")
IDENT_RE = re.compile(r"^[A-Za-z_][A-Za-z0-9_]*$")

CPP_KEYWORDS = frozenset("""
alignas alignof and and_eq asm auto bitand bitor bool break case catch char char8_t char16_t
char32_t class compl concept const consteval constexpr constinit const_cast continue co_await
co_return co_yield decltype default delete do double dynamic_cast else enum explicit export
extern false float for friend goto if inline int long mutable namespace new noexcept not not_eq
nullptr operator or or_eq private protected public register reinterpret_cast requires return
short signed sizeof static static_assert static_cast struct switch template this thread_local
throw true try typedef typeid typename union unsigned using virtual void volatile wchar_t while
xor xor_eq
""".split())
# Names the generated code itself defines at namespace scope.
RESERVED_NAMES = frozenset({"Status", "Encoder", "Decoder", "detail", "to_string", "is_valid",
                            "set_text", "get_text", "std", "constants"})
# Static members every generated message struct defines (plus kMax<Group> per group).
RESERVED_MEMBERS = frozenset({"kMinWireSize", "kFixedWireSize"})

FIELD_KEYS = {
    "scalar": {"name", "type", "value", "endian", "doc"},
    "length": {"name", "type", "encoding", "includes_self", "endian", "doc"},
    "bitfield": {"name", "type", "fields", "bytes", "doc"},
    "group": {"name", "type", "count", "max_count", "fields", "endian", "doc"},
}
TOP_KEYS = {"namespace", "endian", "constants", "enums", "header", "messages"}


class SchemaError(Exception):
    """Raised for any invalid schema; the message names the offending element."""


# --------------------------------------------------------------------------- model

@dataclass
class EnumValue:
    name: str
    value: int
    literal: str


@dataclass
class EnumDef:
    name: str
    underlying: str
    values: List[EnumValue]
    cpp_name: str = ""  # fully-qualified, e.g. ::boe::Side


@dataclass
class ConstantDef:
    name: str
    type: str
    value: int
    literal: str


@dataclass
class Field:
    """One wire field. `kind` is one of scalar, chars, length, bitfield, group."""
    name: str
    kind: str
    cpp_type: str = ""          # member type (scalar/chars) or nested struct name
    wire_type: str = ""         # integer type written on the wire (scalar/length/count)
    unsigned_type: str = ""     # unsigned twin of wire_type, used for byte shuffling
    size: int = 0               # fixed wire size (scalar/chars/length); bitmap bytes for bitfield
    endian: str = "little"
    is_char: bool = False
    is_enum: bool = False
    enum: Optional[EnumDef] = None
    length: int = 0             # char[N]
    constant: Optional[str] = None   # C++ expression of the constant value
    constant_int: Optional[int] = None
    includes_self: bool = False      # length fields
    after_length: bool = False       # field is decoded within a length-bounded region
    sub_fields: List["Field"] = dc_field(default_factory=list)  # bitfield/group members
    bitmap_bytes: int = 0
    count_max: int = 0               # group: maximum row count (min of type max and max_count)
    has_max_count: bool = False
    row_size: int = 0                # group: wire size of one row
    member_type: str = ""            # bitfield/group nested struct type name
    doc: str = ""

    @property
    def is_fixed(self) -> bool:
        return self.kind in ("scalar", "chars", "length")


@dataclass
class Message:
    name: str
    fields: List[Field]
    min_size: int = 0
    is_fixed_size: bool = True
    length_field: Optional[Field] = None
    length_offset: int = 0      # byte offset of the length field (fields before it are fixed-size)


@dataclass
class Model:
    namespace: str
    endian: str
    constants: List[ConstantDef]
    enums: List[EnumDef]
    messages: List[Message]
    schema_path: str = ""

    @property
    def ns_prefix(self) -> str:
        return f"::{self.namespace}::" if self.namespace else "::"


# --------------------------------------------------------------------------- helpers

def _int_range(type_name: str) -> tuple:
    size, signed = INT_TYPES[type_name]
    bits = size * 8
    if signed:
        return -(1 << (bits - 1)), (1 << (bits - 1)) - 1
    return 0, (1 << bits) - 1


def int_literal(type_name: str, value: int) -> str:
    """A C++ expression of exactly `value` with type `type_name`.

    Brace initialisation (not static_cast) so that the compiler rejects any
    narrowing and -Wuseless-cast stays quiet when the suffix already matches.
    """
    lo, _ = _int_range(type_name)
    size, signed = INT_TYPES[type_name]
    if signed and value == lo:
        # The most negative value has no direct literal form.
        return f"std::{type_name}{{{value + 1}LL - 1LL}}"
    suffix = "ULL" if not signed else "LL"
    return f"std::{type_name}{{{value}{suffix}}}"


def _check_ident(name: Any, where: str) -> str:
    if not isinstance(name, str) or not IDENT_RE.match(name):
        raise SchemaError(f"{where}: {name!r} is not a valid C++ identifier")
    if name in CPP_KEYWORDS:
        raise SchemaError(f"{where}: {name!r} is a C++ keyword")
    if name.startswith("__") or re.match(r"^_[A-Z]", name):
        raise SchemaError(f"{where}: {name!r} is a reserved C++ identifier")
    return name


def _check_keys(obj: dict, allowed: set, where: str) -> None:
    extra = sorted(set(obj) - allowed)
    if extra:
        raise SchemaError(f"{where}: unknown key(s) {', '.join(map(str, extra))}; "
                          f"allowed: {', '.join(sorted(allowed))}")


def _as_int(value: Any, where: str) -> int:
    if isinstance(value, bool) or not isinstance(value, int):
        raise SchemaError(f"{where}: expected an integer, got {value!r}")
    return value


def _check_range(type_name: str, value: int, where: str) -> None:
    lo, hi = _int_range(type_name)
    if not lo <= value <= hi:
        raise SchemaError(f"{where}: value {value} does not fit in {type_name} [{lo}, {hi}]")


# --------------------------------------------------------------------------- loader

class _Builder:
    def __init__(self, raw: Any):
        if not isinstance(raw, dict):
            raise SchemaError("schema: top level must be a mapping")
        _check_keys(raw, TOP_KEYS, "schema")
        self.raw = raw
        self.endian = raw.get("endian", "little")
        if self.endian not in ENDIANS:
            raise SchemaError(f"schema: endian must be 'little' or 'big', got {self.endian!r}")
        ns = raw.get("namespace", "")
        if ns is None:
            ns = ""
        if ns:
            for part in str(ns).split("::"):
                _check_ident(part, "schema.namespace")
                if part == "std":
                    raise SchemaError("schema.namespace: 'std' may not be used (adding to namespace std "
                                      "is undefined behaviour, and a nested 'std' hides ::std)")
        self.namespace = str(ns)
        self.constants: Dict[str, ConstantDef] = {}
        self.enums: Dict[str, EnumDef] = {}
        self.global_names: Dict[str, str] = {}

    # -- names shared at namespace scope (enums, messages); constants are scoped in `constants::`
    def _claim(self, name: str, what: str) -> None:
        if name in RESERVED_NAMES:
            raise SchemaError(f"{what} {name!r}: name is reserved by the generated code")
        if name in self.global_names:
            raise SchemaError(f"{what} {name!r}: name already used by {self.global_names[name]}")
        self.global_names[name] = what

    def build(self) -> Model:
        self._load_constants()
        self._load_enums()
        messages = self._load_messages()
        return Model(self.namespace, self.endian, list(self.constants.values()),
                     list(self.enums.values()), messages)

    def _load_constants(self) -> None:
        raw = self.raw.get("constants") or {}
        if not isinstance(raw, dict):
            raise SchemaError("constants: must be a mapping of name -> {type, value}")
        for name, spec in raw.items():
            where = f"constants.{name}"
            _check_ident(name, where)
            if not isinstance(spec, dict):
                raise SchemaError(f"{where}: must be a mapping with 'type' and 'value'")
            _check_keys(spec, {"type", "value", "doc"}, where)
            t = spec.get("type")
            if t not in INT_TYPES:
                raise SchemaError(f"{where}: type must be an integer type, got {t!r}")
            if "value" not in spec:
                raise SchemaError(f"{where}: missing 'value'")
            v = _as_int(spec["value"], where)
            _check_range(t, v, where)
            self.constants[name] = ConstantDef(name, t, v, int_literal(t, v))

    def _load_enums(self) -> None:
        raw = self.raw.get("enums") or {}
        if not isinstance(raw, dict):
            raise SchemaError("enums: must be a mapping")
        for name, spec in raw.items():
            where = f"enums.{name}"
            _check_ident(name, where)
            self._claim(name, f"enum")
            if not isinstance(spec, dict) or not spec:
                raise SchemaError(f"{where}: must be a non-empty mapping")
            if "values" in spec:  # long form {type, values}
                _check_keys(spec, {"type", "values", "doc"}, where)
                underlying = spec.get("type", "uint8_t")
                values = spec["values"]
            else:                 # short form {Name: value}
                underlying = "uint8_t"
                values = spec
            if underlying not in INT_TYPES:
                raise SchemaError(f"{where}: underlying type must be an integer type, got {underlying!r}")
            if not isinstance(values, dict) or not values:
                raise SchemaError(f"{where}: values must be a non-empty mapping")
            seen: Dict[int, str] = {}
            evs = []
            for vname, v in values.items():
                vwhere = f"{where}.{vname}"
                _check_ident(vname, vwhere)
                v = _as_int(v, vwhere)
                _check_range(underlying, v, vwhere)
                if v in seen:
                    raise SchemaError(f"{vwhere}: value {v} duplicates {where}.{seen[v]}")
                seen[v] = vname
                evs.append(EnumValue(vname, v, int_literal(underlying, v)))
            self.enums[name] = EnumDef(name, underlying, evs)
        prefix = f"::{self.namespace}::" if self.namespace else "::"
        for e in self.enums.values():
            e.cpp_name = prefix + e.name

    # -- value references: integer literal, 'c' (char), enums.E.V, constants.C
    def _resolve_value(self, value: Any, f: Field, where: str) -> None:
        if isinstance(value, str) and value.startswith("enums."):
            parts = value.split(".")
            if len(parts) != 3 or parts[1] not in self.enums:
                raise SchemaError(f"{where}: unknown enum reference {value!r}")
            e = self.enums[parts[1]]
            ev = next((x for x in e.values if x.name == parts[2]), None)
            if ev is None:
                raise SchemaError(f"{where}: enum {e.name} has no value {parts[2]!r}")
            if f.is_enum:
                if f.enum is not e:
                    raise SchemaError(f"{where}: field has enum type {f.enum.name} but value is from {e.name}")
                f.constant = f"{e.cpp_name}::{ev.name}"
            else:
                f.constant = None  # set below as integer
            iv = ev.value
        elif isinstance(value, str) and value.startswith("constants."):
            cname = value[len("constants."):]
            if cname not in self.constants:
                raise SchemaError(f"{where}: unknown constant reference {value!r}")
            if f.is_enum:
                raise SchemaError(f"{where}: enum-typed field needs an enums.{f.enum.name}.X value")
            iv = self.constants[cname].value
        elif isinstance(value, str) and f.is_char and len(value) == 1:
            iv = ord(value)
            if iv > 127:
                raise SchemaError(f"{where}: char constant must be ASCII")
        else:
            if f.is_enum:
                raise SchemaError(f"{where}: enum-typed field needs an enums.{f.enum.name}.X value")
            iv = _as_int(value, where)
        if f.is_char:
            if not 0 <= iv <= 127:
                raise SchemaError(f"{where}: char constant {iv} outside ASCII range")
            f.constant = f"static_cast<char>({iv})"
        elif not f.is_enum:
            _check_range(f.wire_type, iv, where)
            f.constant = int_literal(f.wire_type, iv)
        else:
            _check_range(f.wire_type, iv, where)
        f.constant_int = iv

    def _endian(self, spec: dict, where: str) -> str:
        e = spec.get("endian", self.endian)
        if e not in ENDIANS:
            raise SchemaError(f"{where}: endian must be 'little' or 'big', got {e!r}")
        return e

    def _field(self, spec: Any, where: str, context: str) -> Field:
        """context: 'message', 'bitfield' or 'group' (members of those)."""
        if not isinstance(spec, dict):
            raise SchemaError(f"{where}: field must be a mapping with at least 'name' and 'type'")
        if "name" not in spec or "type" not in spec:
            raise SchemaError(f"{where}: field needs 'name' and 'type'")
        name = _check_ident(spec["name"], where)
        where = f"{where} ({name})"
        if name == "std":
            raise SchemaError(f"{where}: a member named 'std' would hide namespace std in the generated code")
        if name in RESERVED_MEMBERS:
            raise SchemaError(f"{where}: {name!r} is reserved for a generated static member")
        t = spec["type"]
        if not isinstance(t, str):
            raise SchemaError(f"{where}: type must be a string, got {t!r}")
        t = t.strip()
        doc = str(spec.get("doc", ""))

        if t in ("length", "bitfield", "group"):
            if context != "message":
                raise SchemaError(f"{where}: '{t}' fields are not allowed inside a {context}")
            _check_keys(spec, FIELD_KEYS[t], where)
            if t == "length":
                return self._length_field(spec, name, where, doc)
            if t == "bitfield":
                return self._bitfield(spec, name, where, doc)
            return self._group(spec, name, where, doc)

        _check_keys(spec, FIELD_KEYS["scalar"], where)
        m = CHAR_ARRAY_RE.match(t)
        if m:
            n = int(m.group(1))
            if n < 1:
                raise SchemaError(f"{where}: char array length must be >= 1")
            if "value" in spec:
                raise SchemaError(f"{where}: char arrays cannot have a constant 'value'")
            if "endian" in spec:
                raise SchemaError(f"{where}: 'endian' does not apply to char arrays")
            return Field(name, "chars", cpp_type=f"std::array<char, {n}>", size=n, length=n, doc=doc)
        f = Field(name, "scalar", doc=doc)
        if t == "char":
            if "endian" in spec:
                raise SchemaError(f"{where}: 'endian' does not apply to char")
            f.cpp_type, f.wire_type, f.unsigned_type, f.size, f.is_char = "char", "uint8_t", "uint8_t", 1, True
        elif t in INT_TYPES:
            f.cpp_type = f.wire_type = t
            f.unsigned_type = UNSIGNED_OF[t]
            f.size = INT_TYPES[t][0]
            f.endian = self._endian(spec, where)
        elif t in self.enums:
            e = self.enums[t]
            f.is_enum, f.enum = True, e
            f.cpp_type = e.cpp_name
            f.wire_type = e.underlying
            f.unsigned_type = UNSIGNED_OF[e.underlying]
            f.size = INT_TYPES[e.underlying][0]
            f.endian = self._endian(spec, where)
        else:
            raise SchemaError(f"{where}: unknown type {t!r}")
        if "value" in spec:
            if context != "message":
                raise SchemaError(f"{where}: constant 'value' fields are only allowed at message level")
            self._resolve_value(spec["value"], f, where)
        return f

    def _length_field(self, spec: dict, name: str, where: str, doc: str) -> Field:
        enc = spec.get("encoding", "uint16_t")
        if enc not in INT_TYPES or INT_TYPES[enc][1]:
            raise SchemaError(f"{where}: length encoding must be an unsigned integer type, got {enc!r}")
        inc = spec.get("includes_self", False)
        if not isinstance(inc, bool):
            raise SchemaError(f"{where}: includes_self must be true or false")
        return Field(name, "length", wire_type=enc, unsigned_type=enc, size=INT_TYPES[enc][0],
                     endian=self._endian(spec, where), includes_self=inc, doc=doc)

    def _sub_fields(self, spec: dict, where: str, context: str) -> List[Field]:
        raw = spec.get("fields")
        if not isinstance(raw, list) or not raw:
            raise SchemaError(f"{where}: 'fields' must be a non-empty list")
        subs = [self._field(s, f"{where}.fields[{i}]", context) for i, s in enumerate(raw)]
        names = set()
        for s in subs:
            if s.name in names:
                raise SchemaError(f"{where}: duplicate field name {s.name!r}")
            names.add(s.name)
        return subs

    def _bitfield(self, spec: dict, name: str, where: str, doc: str) -> Field:
        subs = self._sub_fields(spec, where, "bitfield")
        need = (len(subs) + 7) // 8
        nbytes = spec.get("bytes", need)
        nbytes = _as_int(nbytes, f"{where}.bytes")
        if nbytes < need:
            raise SchemaError(f"{where}: {len(subs)} optional fields need at least {need} bitmap byte(s), "
                              f"'bytes' is {nbytes}")
        if nbytes > 8:
            raise SchemaError(f"{where}: at most 8 bitmap bytes are supported")
        return Field(name, "bitfield", member_type=f"{name}Bits", sub_fields=subs, size=nbytes,
                     bitmap_bytes=nbytes, doc=doc)

    def _group(self, spec: dict, name: str, where: str, doc: str) -> Field:
        count = spec.get("count", "uint8_t")
        if count not in INT_TYPES or INT_TYPES[count][1]:
            raise SchemaError(f"{where}: group count must be an unsigned integer type, got {count!r}")
        subs = self._sub_fields(spec, where, "group")
        _, type_max = _int_range(count)
        limit = type_max
        has_max = "max_count" in spec
        if has_max:
            mc = _as_int(spec["max_count"], f"{where}.max_count")
            if not 0 <= mc <= type_max:
                raise SchemaError(f"{where}: max_count {mc} must be within [0, {type_max}] for {count}")
            limit = mc
        row = sum(s.size for s in subs)
        return Field(name, "group", member_type=f"{name}Entry", wire_type=count,
                     unsigned_type=count, size=INT_TYPES[count][0], endian=self._endian(spec, where),
                     sub_fields=subs, count_max=limit, has_max_count=has_max, row_size=row, doc=doc)

    def _load_messages(self) -> List[Message]:
        header_raw = self.raw.get("header") or []
        if not isinstance(header_raw, list):
            raise SchemaError("header: must be a list of fields")
        raw = self.raw.get("messages")
        if not isinstance(raw, dict) or not raw:
            raise SchemaError("messages: must be a non-empty mapping of name -> list of fields")
        out = []
        for mname, fields_raw in raw.items():
            where = f"messages.{mname}"
            _check_ident(mname, where)
            self._claim(mname, "message")
            if not isinstance(fields_raw, list):
                raise SchemaError(f"{where}: must be a list of fields")
            specs = [(f"header[{i}]", s) for i, s in enumerate(header_raw)] + \
                    [(f"{where}[{i}]", s) for i, s in enumerate(fields_raw)]
            if not specs:
                raise SchemaError(f"{where}: message has no fields")
            fields = [self._field(s, w, "message") for w, s in specs]
            out.append(self._finish_message(mname, fields, where))
        return out

    def _finish_message(self, name: str, fields: List[Field], where: str) -> Message:
        names = set()
        for f in fields:
            if f.name in names:
                raise SchemaError(f"{where}: duplicate field name {f.name!r}")
            if f.name == name:
                raise SchemaError(f"{where}: field {f.name!r} may not share the message's name")
            names.add(f.name)
        for f in fields:
            if f.kind == "group" and f"kMax{f.name}" in names:
                raise SchemaError(f"{where}: field 'kMax{f.name}' is reserved for group {f.name!r}'s "
                                  f"generated limit")
        for f in fields:
            if f.kind in ("bitfield", "group") and f.member_type in names:
                raise SchemaError(f"{where}: generated type {f.member_type!r} for field {f.name!r} "
                                  f"collides with a field name")
            if f.kind in ("bitfield", "group") and any(s.name == f.member_type for s in f.sub_fields):
                raise SchemaError(f"{where}: member {f.member_type!r} of {f.name!r} may not share the "
                                  f"name of its generated struct")
        lengths = [f for f in fields if f.kind == "length"]
        if len(lengths) > 1:
            raise SchemaError(f"{where}: at most one length field per message")
        msg = Message(name, fields)
        if lengths:
            msg.length_field = lengths[0]
            seen = False
            offset = 0
            for f in fields:
                if seen:
                    f.after_length = True
                if f is lengths[0]:
                    seen = True
                    msg.length_offset = offset
                elif not seen:
                    if not f.is_fixed:
                        raise SchemaError(f"{where}: field {f.name!r} before the length field must be "
                                          f"fixed-size (scalar or char array)")
                    offset += f.size
        msg.min_size = sum(f.size for f in fields)
        msg.is_fixed_size = all(f.is_fixed for f in fields)
        return msg


def load_schema(raw: Any) -> Model:
    """Validate an already-parsed schema (dict) and return the model."""
    return _Builder(raw).build()


def load_schema_file(path: str) -> Model:
    try:
        with open(path, "r", encoding="utf-8") as fh:
            raw = yaml.safe_load(fh)
    except OSError as exc:
        raise SchemaError(f"{path}: cannot read schema: {exc.strerror or exc}") from exc
    except yaml.YAMLError as exc:
        raise SchemaError(f"{path}: invalid YAML: {exc}") from exc
    model = load_schema(raw)
    model.schema_path = os.path.basename(path)
    return model


# --------------------------------------------------------------------------- rendering

def make_env(template_dir: str = HERE) -> Environment:
    return Environment(loader=FileSystemLoader(template_dir), undefined=StrictUndefined,
                       trim_blocks=True, lstrip_blocks=True, keep_trailing_newline=True)


def render(model: Model, template_dir: str = HERE) -> Dict[str, str]:
    """Render all headers; returns {filename: text}."""
    env = make_env(template_dir)
    out = {}
    for name in TEMPLATE_NAMES:
        text = env.get_template(name + ".j2").render(model=model, schema_name=model.schema_path or "schema")
        # Normalise: no trailing whitespace, at most one blank line in a row.
        lines = [ln.rstrip() for ln in text.splitlines()]
        cleaned: List[str] = []
        for ln in lines:
            if ln == "" and cleaned and cleaned[-1] == "":
                continue
            cleaned.append(ln)
        out[name] = "\n".join(cleaned).strip("\n") + "\n"
    return out


def generate(schema_path: str, out_dir: str, template_dir: str = HERE) -> List[str]:
    model = load_schema_file(schema_path)
    files = render(model, template_dir)
    os.makedirs(out_dir, exist_ok=True)
    written = []
    for name, text in files.items():
        path = os.path.join(out_dir, name)
        # Only touch files whose content changed, so build systems don't rebuild needlessly.
        try:
            with open(path, "r", encoding="utf-8", newline="") as fh:
                if fh.read() == text:
                    written.append(path)
                    continue
        except FileNotFoundError:
            pass
        with open(path, "w", encoding="utf-8", newline="\n") as fh:
            fh.write(text)
        written.append(path)
    return written


def main(argv: Optional[List[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--schema", default=os.path.join(HERE, "schema.yaml"))
    ap.add_argument("--out-dir", default=HERE)
    ap.add_argument("--templates", default=HERE)
    args = ap.parse_args(argv)
    try:
        for p in generate(args.schema, args.out_dir, args.templates):
            print(f"generated {p}")
    except SchemaError as exc:
        print(f"schema error: {exc}", file=sys.stderr)
        return 2
    except OSError as exc:  # e.g. unreadable template dir or unwritable --out-dir
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    sys.exit(main())
