#!/usr/bin/env bash
#
# mayhem/build.sh — build this repo's fuzz harness(es). EDIT per repo.
#
# Runs inside the commit image (mayhem/Dockerfile) as `mayhem` in /mayhem. The base image
# (ghcr.io/savantenvs/base) already exports the build contract — use these, don't redefine:
#   CC, CXX             stock clang / clang++
#   LIB_FUZZING_ENGINE  -fsanitize=fuzzer   (link into each harness that has a LLVMFuzzer entry)
#   SANITIZER_FLAGS     -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer
#                       (ASan + UBSan, both set to HALT — so Mayhem catches memory AND UB defects)
#   DEBUG_FLAGS         -g -gdwarf-3   (DWARF debug info — always on for fuzz/standalone builds,
#                       independent of the sanitizer off-switch; DWARF version must be < 4)
#   RUST_DEBUG_FLAGS    -C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3
#                       (thread through RUSTFLAGS on every cargo-fuzz build)
#   GO_DEBUG_FLAGS      -gcflags=all=-N -l
#                       (thread through go build / go-fuzz-build so the linked ELF keeps symbols)
#   SRC                 /mayhem (the repo source)
#
# Contract: build EVERYTHING here — one runnable binary per fuzz harness, AND the project's test
# suite (so mayhem/test.sh only has to RUN it, never compile). Keep it ADDITIVE (build upstream as
# upstream documents; don't edit upstream files). IMPORTANT: build the PROJECT ITSELF with
# $SANITIZER_FLAGS and $DEBUG_FLAGS (not just the harness) so the fuzzed code is instrumented
# AND carries DWARF < 4 symbols — otherwise ASan/UBSan only see the harness, not the library
# you're trying to find bugs in, and backtraces won't resolve project source lines. Build the TEST
# suite with the project's NORMAL flags (a clean, independent build) so test.sh stays an honest
# functional oracle and won't false-fail on benign UB. Leave the test binary/runner where test.sh
# expects it.
set -euo pipefail

# clang rejects SOURCE_DATE_EPOCH='' (empty) — it must be unset or a valid integer.
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH

# Build knobs come from the ENVIRONMENT (overridable), with sane defaults — no if-statements,
# just parameter-expansion fallbacks. Default sanitizers are the base's ASan+UBSan (halting); override
# per build via the Dockerfile's `--build-arg SANITIZER_FLAGS="..."`.
# NB: SANITIZER_FLAGS uses `=` (no colon) on purpose — `=` only fills when the var is UNSET, so an
# explicit EMPTY value (`--build-arg SANITIZER_FLAGS=`) is honored and builds with NO sanitizers
# (useful when you want the program's natural crash / full backtrace, not an ASan report). The other
# knobs use `:=` (default on empty too). MAYHEM_JOBS sets build parallelism (falls back to nproc).
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
# DEBUG_FLAGS carries DWARF debug info INDEPENDENTLY of the sanitizer off-switch (so an empty
# SANITIZER_FLAGS still yields DWARF symbols). DWARF MUST be < 4 (Mayhem triage can't read >=4); clang-19's
# plain `-g` emits DWARF-5, so `-gdwarf-3` is explicit. Apply $DEBUG_FLAGS to the fuzz/harness/standalone
# builds (NOT the test/oracle build). Rust/Go carry the same intent via their language flags below.
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${RUST_DEBUG_FLAGS:=-C debuginfo=2 -C force-frame-pointers=yes -C llvm-args=-gdwarf-3}"
: "${GO_DEBUG_FLAGS:=-gcflags=all=-N -l}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
# COVERAGE_FLAGS: empty by default → no effect on the normal oracle build. Set it via the Dockerfile's
# `--build-arg COVERAGE_FLAGS="-fprofile-instr-generate -fcoverage-mapping"` to instrument the TEST
# build for source-coverage measurement (how much of the project the test suite actually exercises —
# a quality signal for the oracle; complements the anti-reward-hack sabotage check). APPEND it to the
# test build's compile+link flags in step 3 (NOT the fuzz build); after `test.sh` runs, merge with
# `llvm-profdata` and report with `llvm-cov`. Empty value is honored (`=`, not `:=`).
: "${COVERAGE_FLAGS=}"
export SANITIZER_FLAGS DEBUG_FLAGS RUST_DEBUG_FLAGS GO_DEBUG_FLAGS CC CXX LIB_FUZZING_ENGINE MAYHEM_JOBS COVERAGE_FLAGS

cd "$SRC"

# Upstream's submodules (imgui, implot, glfw) come pinned from /opt/toolchains/deps (mayhem/Dockerfile).
: "${DPG_IMGUI_DIR:?}" ; : "${DPG_IMPLOT_DIR:?}" ; : "${DPG_GLFW_DIR:?}"
PY_LDFLAGS="$(python3-config --embed --ldflags)"
LIBS="$DPG_GLFW_DIR/lib/libglfw3.a $PY_LDFLAGS -lGL -lX11 -lpthread -ldl -lutil -lm"
OUT="$SRC/mayhem/out"            # gitignored (upstream's root .gitignore ignores out/)
mkdir -p "$OUT"

# Coverage instrumentation for the fuzzed code (SanCov; LIB_FUZZING_ENGINE only instruments at link).
# UBSan's vptr check is relaxed: mvAppItem::~mvAppItem (mvAppItem.cpp:40) static_casts `this` to
# mvTable inside the base destructor, which UBSan flags on every table teardown (every input that
# creates a table), drowning everything else. ASan and the rest of UBSan stay on and halting.
FUZZ_CFLAGS="-fsanitize=fuzzer-no-link -fno-sanitize=vptr"

# 1) DearPyGui itself (src/ + imgui/implot/imnodes/...) with the sanitizers, as a static lib.
# Asserts: -DNDEBUG (as upstream's distribution.cmake) turns off only plain assert(): DearPyGui puts
# `assert(false && "...")` right before its error returns (mvPyUtils.cpp:2101 "Not enough arguments
# provided"), so it would abort on every rejected API call. Every IM_ASSERT (DearPyGui's registry
# invariants and all of imgui/implot/imnodes/ImGuiFileDialog), and every STBI_ASSERT/STBIW_ASSERT in
# the stb_image decoders, stays live through mayhem/im_assert.h,
# whose handler (mayhem/im_assert.cc) aborts unless a Python error is already pending.
ASSERT_FLAGS="-DNDEBUG -include $SRC/mayhem/im_assert.h"
make -C "$SRC/mayhem" -j"$MAYHEM_JOBS" SRC="$SRC" OUT="$OUT/fuzz" FLAGS="-O1 $ASSERT_FLAGS $SANITIZER_FLAGS $FUZZ_CFLAGS $DEBUG_FLAGS"

# 2) Harnesses: libFuzzer binary + standalone reproducer each; LSan off via lsan_off.cc.
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"
PYINC="$(python3-config --includes)"
$CXX -std=c++17 -O1 $SANITIZER_FLAGS $FUZZ_CFLAGS $DEBUG_FLAGS $PYINC -c "$SRC/mayhem/im_assert.cc" -o "$OUT/im_assert.o"
for h in fuzz_load_image fuzz_item_ops fuzz_item_values; do
  $CXX -std=c++17 -O1 $ASSERT_FLAGS $SANITIZER_FLAGS $FUZZ_CFLAGS $DEBUG_FLAGS $PYINC -I"$SRC/src" -I"$DPG_IMGUI_DIR" -I"$DPG_IMPLOT_DIR" -DIMGUI_USER_CONFIG='"mvImGuiConfig_linux.h"' -c "$SRC/mayhem/harness/$h.cpp" -o "$OUT/$h.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE "$OUT/$h.o" "$OUT/lsan_off.o" "$OUT/im_assert.o" \
      "$OUT/fuzz/libdpg.a" $LIBS -o "$SRC/mayhem/out/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS "$OUT/standalone_main.o" "$OUT/$h.o" "$OUT/lsan_off.o" "$OUT/im_assert.o" \
      "$OUT/fuzz/libdpg.a" $LIBS -o "$SRC/mayhem/out/$h-standalone"
done

# 3) Self-test runner (upstream's testing/simple_tests.py suite) with normal flags, no sanitizers.
make -C "$SRC/mayhem" -j"$MAYHEM_JOBS" SRC="$SRC" OUT="$OUT/test" FLAGS="-O1 -DNDEBUG $COVERAGE_FLAGS"
$CXX -std=c++17 -O1 $COVERAGE_FLAGS $PYINC -I"$SRC/src" "$SRC/mayhem/harness/dpg_selftest.cpp" \
    "$OUT/test/libdpg.a" $LIBS $COVERAGE_FLAGS -o "$OUT/dpg_selftest"
echo "built: $(ls "$OUT")"
