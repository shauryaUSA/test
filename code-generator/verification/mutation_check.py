"""Mutation check: proves the C++ test suites detect real codec bugs.

For each mutant, a copy of the generator + templates is modified, the three
schemas are regenerated into a temp dir, the three C++ test programs are
compiled with the project's warning flags and run. A mutant is "killed" when
compilation fails or at least one test program exits non-zero. The unmodified
sources are run first as a control and must pass.

Usage:  python verification/mutation_check.py [--cxx g++]
Exit code 0 only if the control passes and every mutant is killed.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCES = ["generator.py", "Msgs.h.j2", "Encoder.h.j2", "Decoder.h.j2"]
SUITES = [  # (test source, schema)
    ("tests/test_codec.cpp", "schema.yaml"),
    ("tests/test_features.cpp", "tests/schemas/features.yaml"),
    ("tests/test_legacy.cpp", "tests/schemas/legacy.yaml"),
]
FLAGS = ["-std=c++17", "-O1", "-Wall", "-Wextra", "-Wpedantic", "-Werror"]

# (description, file, original text, replacement)
MUTANTS = [
    ("writer ignores big endian", "Encoder.h.j2",
     "const std::size_t byte = big_endian ? (n - 1 - i) : i;", "const std::size_t byte = i; (void)big_endian;"),
    ("reader ignores big endian", "Decoder.h.j2",
     "const std::size_t byte = big_endian ? (n - 1 - i) : i;", "const std::size_t byte = i; (void)big_endian;"),
    ("decoder skips enum validation", "Decoder.h.j2",
     "    if (!is_valid({{ target }})) return Status::BadEnum;", "    (void)0;"),
    ("decoder skips trailing-frame check", "Decoder.h.j2",
     "if (r.pos() != message_end) return Status::BadLength;", "(void)message_end;"),
    ("decoder accepts unknown bitmap bits", "Decoder.h.j2",
     "!= 0) return Status::BadBitfield;", "!= 0 && false) return Status::BadBitfield;"),
    ("decoder ignores max_count", "Decoder.h.j2",
     "if (detail::exceeds(count, {{ Q }}::kMax{{ f.name }})) return Status::GroupTooLarge;", ""),
    ("decoder skips constant check", "Decoder.h.j2",
     ")) return Status::BadConstant;", ") && false) return Status::BadConstant;"),
    ("bitmap bits numbered from 1", "Encoder.h.j2",
     "bits |= std::uint64_t{1} << {{ loop.index0 }};", "bits |= std::uint64_t{1} << {{ loop.index }};"),
    ("bitmap bytes written big endian", "Encoder.h.j2",
     "w.put<std::uint8_t>(static_cast<std::uint8_t>((bits >> {{ 8 * i }}u) & 0xFFu), false);",
     "w.put<std::uint8_t>(static_cast<std::uint8_t>((bits >> {{ 8 * (f.bitmap_bytes - 1 - i) }}u) & 0xFFu), false);"),
    ("length value always excludes itself", "Encoder.h.j2",
     "{{ m.length_offset + (0 if L.includes_self else L.size) }}u", "{{ m.length_offset + L.size }}u"),
    ("encoder skips enum validation", "Encoder.h.j2",
     "            if (!is_valid(row.{{ s.name }})) return Status::BadEnum;", "            (void)row;"),
    ("encoder ignores group limit", "Encoder.h.j2",
     "if (detail::exceeds(msg.{{ f.name }}.size(), {{ Q }}::kMax{{ f.name }})) return Status::GroupTooLarge;", ""),
    ("encoder checks capacity off by one", "Encoder.h.j2",
     "if (buf == nullptr || cap < total) return Status::BufferTooSmall;",
     "if (buf == nullptr || cap + 1 < total) return Status::BufferTooSmall;"),
    ("char arrays truncated by one byte", "Encoder.h.j2",
     "w.put_bytes({{ expr }}.data(), {{ f.length }}u);", "w.put_bytes({{ expr }}.data(), {{ f.length - 1 }}u);"),
    ("equality ignores last field", "Msgs.h.j2",
     "{% for n in names %}a.{{ n }} == b.{{ n }}", "{% for n in names[:-1] %}a.{{ n }} == b.{{ n }}"),
    ("group row size miscomputed", "generator.py",
     "row = sum(s.size for s in subs)", "row = sum(s.size for s in subs) + 1"),
    ("decoder does not reset the message", "Decoder.h.j2",
     "        msg = {{ Q }}{};", "        (void)0;"),
    ("decoder accepts length smaller than itself", "Decoder.h.j2",
     "if (raw < {{ f.size }}u) return Status::BadLength;", ""),
    ("generator: duplicate enum values accepted", "generator.py",
     "if v in seen:", "if False:"),
    ("generator: constant range not checked", "generator.py",
     "            _check_range(f.wire_type, iv, where)\n            f.constant = int_literal(f.wire_type, iv)",
     "            f.constant = int_literal(f.wire_type, iv)"),
    ("generator: nested groups allowed", "generator.py",
     "            if context != \"message\":\n                raise SchemaError(f\"{where}: '{t}' fields are not allowed",
     "            if False:\n                raise SchemaError(f\"{where}: '{t}' fields are not allowed"),
    ("generator: bitmap size ignored in min size", "generator.py",
     "sub_fields=subs, size=nbytes,", "sub_fields=subs, size=0,"),
    ("generator: per-field endian override ignored", "generator.py",
     "e = spec.get(\"endian\", self.endian)", "e = self.endian"),
    # --- added after the independent audit (its surviving mutants + new checks) ---
    ("length limit 2^n instead of 2^n-1", "Encoder.h.j2",
     "{{ 2 ** (8 * L.size) - 1 }}ull", "{{ 2 ** (8 * L.size) }}ull"),
    ("decoder trusts group count (no remaining-input check)", "Decoder.h.j2",
     "            if (detail::exceeds(count, r.remaining() / {{ f.row_size }}u)) return {{ fail }};\n", ""),
    ("decoder does not bound reads by the length field", "Decoder.h.j2",
     "            r.limit(message_end);\n", ""),
    ("encoder writes a byte before the BadLength check", "Encoder.h.j2",
     "        const std::size_t length_value = total -",
     "        buf[0] = 0xAB;\n        const std::size_t length_value = total -"),
    ("encoder writes a byte before validating", "Encoder.h.j2",
     "        written = 0;\n", "        written = 0;\n        if (buf != nullptr && cap != 0) buf[0] = 0xAB;\n"),
    ("encoder sets `written` on failure", "Encoder.h.j2",
     "        written = 0;\n", "        written = 1;\n"),
    ("generator: reserved static member names allowed", "generator.py",
     "        if name in RESERVED_MEMBERS:", "        if False:"),
    ("generator: kMax<Group> field allowed", "generator.py",
     'if f.kind == "group" and f"kMax{f.name}" in names:', "if False:"),
    ("generator: namespace std allowed", "generator.py",
     '                if part == "std":', "                if False:"),
    ("generator: 'constants' not reserved", "generator.py",
     '"get_text", "std", "constants"})', '"get_text", "std"})'),
    ("generator: missing schema file not caught", "generator.py",
     "    except OSError as exc:\n        raise SchemaError", "    except KeyError as exc:\n        raise SchemaError"),
    ("optional fields decoded in reverse order", "Decoder.h.j2",
     "{% for s in f.sub_fields %}\n            if ((bits", "{% for s in f.sub_fields | reverse %}\n            if ((bits"),
]


def run(cmd, cwd):
    return subprocess.run(cmd, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)


def trial(cxx, mutate=None):
    """Returns (passed: bool, detail: str)."""
    with tempfile.TemporaryDirectory() as tmp:
        for s in SOURCES:
            shutil.copy(os.path.join(ROOT, s), tmp)
        if mutate:
            _, fname, old, new = mutate
            path = os.path.join(tmp, fname)
            with open(path, encoding="utf-8") as fh:
                text = fh.read()
            if text.count(old) < 1:
                return None, f"mutation pattern not found in {fname}"
            with open(path, "w", encoding="utf-8", newline="\n") as fh:
                fh.write(text.replace(old, new))
        for i, (src, schema) in enumerate(SUITES):
            gen = os.path.join(tmp, f"gen{i}")
            r = run([sys.executable, os.path.join(tmp, "generator.py"), "--schema", os.path.join(ROOT, schema),
                     "--out-dir", gen, "--templates", tmp], ROOT)
            if r.returncode != 0:
                return False, f"generator failed: {r.stdout.strip()[-200:]}"
            exe = os.path.join(tmp, f"t{i}.exe")
            r = run([cxx, *FLAGS, "-I", gen, "-I", os.path.join(ROOT, "tests"), os.path.join(ROOT, src), "-o", exe],
                    ROOT)
            if r.returncode != 0:
                return False, f"{src}: compile error"
            r = run([exe], ROOT)
            if r.returncode != 0:
                failed = [ln for ln in r.stdout.splitlines() if ln.startswith("[FAIL]")]
                if not failed:  # died before reporting (crash, std::terminate, ...)
                    tail = r.stdout.strip().splitlines()[-2:]
                    return False, f"{src}: aborted with exit code {r.returncode}; last output {tail}"
                return False, f"{src}: {len(failed)} failing test(s) e.g. {failed[:2]}"
        # Generator mutants are also run against the Python unit tests (template
        # mutants are not: the committed-headers check would kill them trivially).
        if mutate is None or mutate[1] == "generator.py":
            shutil.copytree(os.path.join(ROOT, "tests"), os.path.join(tmp, "tests"))
            for f in ("schema.yaml", "Msgs.h", "Encoder.h", "Decoder.h"):
                shutil.copy(os.path.join(ROOT, f), tmp)
            r = run([sys.executable, "-m", "unittest", "discover", "-s", "tests", "-p", "test_*.py"], tmp)
            if r.returncode != 0:
                fails = [ln for ln in r.stdout.splitlines() if ln.startswith(("FAIL:", "ERROR:"))]
                return False, f"python unit tests failed: {fails[:2]}"
        return True, "all suites passed"


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cxx", default="g++")
    ap.add_argument("--only", help="run only mutants whose description contains this text")
    args = ap.parse_args()
    ok, detail = trial(args.cxx)
    print(f"control (unmodified): {'PASS' if ok else 'FAIL'} - {detail}")
    if not ok:
        return 1
    survivors = 0
    mutants = [m for m in MUTANTS if not args.only or args.only in m[0]]
    for m in mutants:
        passed, detail = trial(args.cxx, m)
        if passed is None:
            status = "ERROR"
            survivors += 1
        elif passed:
            status = "SURVIVED"
            survivors += 1
        else:
            status = "KILLED"
        print(f"mutant {m[0]!r}: {status} - {detail}")
    print(f"{len(mutants) - survivors}/{len(mutants)} mutants killed")
    return 0 if survivors == 0 else 1


if __name__ == "__main__":
    sys.exit(main())
