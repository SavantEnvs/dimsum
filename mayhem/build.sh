#!/usr/bin/env bash
# Builds the two libFuzzer harnesses (+ -standalone reproducers) and the selftest.
# dimsum is header-only (Bazel upstream); we compile directly with clang, no network needed.
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${SRC:=/mayhem}"
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE COVERAGE_FLAGS
cd "$SRC"

# SSE4.1 is the baseline x86 backend dimsum_fuzz.cc was written against.
# The vendored libc++ `simd` header uses uint8_t etc. without including <cstdint> (Bazel's
# toolchain pulled it in transitively), so force-include the standard headers it relies on.
ARCH="-msse4.1 -std=c++17 -O1 -include cstdint -include cstring -include cmath -include climits"
INC="-I$SRC"

$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "/tmp/dimsum_standalone_main.o"
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "/tmp/dimsum_lsan_off.o"

build_harness() {  # <source> <binary-name>
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $ARCH $INC $LIB_FUZZING_ENGINE "$1" "/tmp/dimsum_lsan_off.o" -o "$SRC/$2"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $ARCH $INC "$1" "/tmp/dimsum_standalone_main.o" "/tmp/dimsum_lsan_off.o" -o "$SRC/$2-standalone"
}
build_harness "$SRC/dimsum_fuzz.cc" dimsum-fuzz
build_harness "$SRC/mayhem/dimsum_ops_fuzz.cc" dimsum-ops-fuzz

# Functional test binary: project's NORMAL flags, no sanitizers.
$CXX -O2 -msse4.1 -std=c++17 -include cstdint -include cstring -include cmath -include climits $COVERAGE_FLAGS $INC "$SRC/mayhem/selftest.cc" -o "$SRC/dimsum-selftest"

# Upstream's gtest suites (dimsum_test.cc, dimsum_x86_test.cc), normal flags, no sanitizers, built the way
# upstream's test.sh does for each backend: SSE4.1 and the simulated (portable) backend.
# clang_integration_test.cc defines no TEST() cases, so it is not built.
GT="-include cstdint -include cstring -include cmath -include climits -std=c++17 -O1 $COVERAGE_FLAGS $INC"
for v in sse41 simulated; do
  case $v in sse41) VF="-msse4.1";; simulated) VF="-DDIMSUM_USE_SIMULATED";; esac
  $CXX $GT $VF "$SRC/dimsum_test.cc" -lgtest -lgtest_main -lpthread -o "$SRC/dimsum-gtest-$v"
done
$CXX $GT -msse4.1 "$SRC/dimsum_x86_test.cc" -lgtest -lgtest_main -lpthread -o "$SRC/dimsum-gtest-x86"
