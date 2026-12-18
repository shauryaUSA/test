#!/usr/bin/env bash
# Reproduces every log in verification/logs/ from a clean build directory.
#
#   PYTHON=.venv/Scripts/python BUILD_DIR=/tmp/cg-build verification/run_all.sh [-G "MinGW Makefiles"]
#
# Extra arguments are passed to the CMake configure step. Absolute paths are
# replaced with <repo> / <build> / <home> in the saved logs.
set -u
cd "$(dirname "$0")/.."
REPO="$(pwd)"
PYTHON="${PYTHON:-python3}"
case "$PYTHON" in */*) case "$PYTHON" in /*|?:*) ;; *) PYTHON="$REPO/$PYTHON" ;; esac ;; *) PYTHON="$(command -v "$PYTHON")" ;; esac
BUILD_DIR="${BUILD_DIR:-$REPO/build}"
LOGS="$REPO/verification/logs"
mkdir -p "$LOGS"

scrub() {
  "$PYTHON" "$REPO/verification/scrub_paths.py" "$REPO" "$BUILD_DIR" "${HOME:-}" "${USERPROFILE:-}"
}

run() {  # run <logfile> <command...>
  local log="$1"; shift
  { echo "\$ $*"; "$@" 2>&1; echo "exit=$?"; } | scrub > "$LOGS/$log"
  tail -n 3 "$LOGS/$log"
}

rm -rf "$BUILD_DIR"
{
  echo "# Toolchain"
  for t in "c++ --version" "g++ --version" "cmake --version" "$PYTHON --version"; do
    echo "\$ $t"; $t 2>&1 | head -n 1
  done
  echo "\$ $PYTHON -c 'import yaml, jinja2; print(yaml.__version__, jinja2.__version__)'"
  "$PYTHON" -c 'import yaml, jinja2; print(yaml.__version__, jinja2.__version__)'
} 2>&1 | scrub > "$LOGS/01_toolchain.txt"
run 02_configure.txt cmake -S . -B "$BUILD_DIR" -DPython3_EXECUTABLE="$PYTHON" "$@"
run 03_build.txt cmake --build "$BUILD_DIR" -j 8
run 03b_compile_flags.txt grep -H CXX_FLAGS "$BUILD_DIR"/CMakeFiles/test_codec.dir/flags.make "$BUILD_DIR"/CMakeFiles/test_features.dir/flags.make "$BUILD_DIR"/CMakeFiles/test_legacy.dir/flags.make "$BUILD_DIR"/CMakeFiles/header_check_main.dir/flags.make
run 04_ctest.txt ctest --test-dir "$BUILD_DIR" --output-on-failure --no-tests=error -V
run 05_python_unittest.txt "$PYTHON" -m unittest discover -s tests -p "test_*.py" -v
[ -n "${SKIP_MUTATION:-}" ] || run 06_mutation_check.txt "$PYTHON" verification/mutation_check.py
