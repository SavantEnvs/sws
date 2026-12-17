#!/usr/bin/env bash
# mayhem/build.sh — build SWS's fuzz harnesses and its known-answer oracle.
#
# SWS is a REAPER plugin (one shared lib, CMake + php codegen + the REAPER host). The fuzzed parsers
# don't need the host: each harness links only the translation units on its path, plus
# reaper/reaper.cpp (REAPERAPI_IMPLEMENT: every REAPER API function pointer as a NULL global) and
# the few API stubs the harness sets. -ffunction-sections + --gc-sections drop the unused
# functions of the large TUs (and their references to the host/UI).
set -euo pipefail
[ -n "${SOURCE_DATE_EPOCH:-}" ] || unset SOURCE_DATE_EPOCH
: "${SANITIZER_FLAGS=-fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer}"
: "${DEBUG_FLAGS:=-g -gdwarf-3}"
: "${CC:=clang}" ; : "${CXX:=clang++}" ; : "${LIB_FUZZING_ENGINE:=-fsanitize=fuzzer}"
: "${MAYHEM_JOBS:=$(nproc)}"
: "${COVERAGE_FLAGS=}"
: "${SRC:=/mayhem}"
cd "$SRC"

OUT="$SRC/mayhem/out"            # gitignored (mayhem/.gitignore); rebuilt from scratch each run
rm -rf "$OUT"; mkdir -p "$OUT/gen"
: > "$OUT/gen/taglib_config.h"   # TagLib's generated config; TagLib itself is not linked

DEFS="-fsigned-char -DSWELL_PROVIDED_BY_APP -DWDL_NO_DEFINE_MINMAX -D_FILE_OFFSET_BITS=64 -DTAGLIB_STATIC"
INCS="-I$OUT/gen -I$SRC -I$SRC/vendor -I$SRC/vendor/WDL -I$SRC/vendor/WDL/WDL -I$SRC/vendor/reaper-sdk/sdk \
      -I$SRC/vendor/taglib -I$SRC/vendor/taglib/taglib -I$SRC/vendor/taglib/taglib/toolkit"
SECT="-ffunction-sections -fdata-sections -fsanitize-address-globals-dead-stripping"
CXXSTD="-std=c++17 -w"

# Per-harness translation units (beside the harness and reaper/reaper.cpp).
declare -A TUS=(
  [fuzz_base64]="nofish/NF_ReaScript.cpp Utility/Base64.cpp Utility/ReaScript_Utility.cpp"
  [fuzz_chunk]="SnM/SnM_Chunk.cpp ObjectState/ObjectState.cpp SnM/SnM_Track.cpp SnM/SnM_FXChain.cpp"
  [fuzz_playlist]="IX/PlaylistImport.cpp"
  [fuzz_snapshot]="Snapshots/SnapshotClass.cpp ObjectState/TrackSends.cpp ObjectState/ObjectState.cpp SnM/SnM_Chunk.cpp SnM/SnM_Track.cpp SnM/SnM_FXChain.cpp Utility/Base64.cpp sws_util.cpp vendor/WDL/WDL/projectcontext.cpp"
  [fuzz_groove]="Fingers/GrooveTemplates.cpp"
  [fuzz_miditake]="Fingers/RprMidiTake.cpp Fingers/RprMidiTemplate.cpp Fingers/RprMidiEvent.cpp Fingers/RprNode.cpp Fingers/RprStateChunk.cpp Fingers/RprTake.cpp Fingers/RprItem.cpp Fingers/RprTrack.cpp Fingers/RprException.cpp Fingers/RprMidiCCLane.cpp Fingers/StringUtil.cpp Fingers/TimeMap.cpp Utility/Base64.cpp"
)

# compile <objdir> <flags> <src...>: one object per source, in parallel.
compile_one() { exec $CXX $2 -c "$SRC/$3" -o "$1/$(echo "$3" | tr / _).o"; }
export -f compile_one; export CXX SRC
compile() {
  local dir="$1" flags="$2"; shift 2
  mkdir -p "$dir"
  printf '%s\n' "$@" | sort -u | xargs -P"$MAYHEM_JOBS" -I{} bash -c 'compile_one "$@"' _ "$dir" "$flags" {}
}

ALL_TUS="reaper/reaper.cpp mayhem/harnesses/host_stubs.cpp $(printf '%s ' "${TUS[@]}")"

# 1) Sanitized, DWARF-3 objects of the project code + harnesses: one set with SanCov
#    (-fsanitize=fuzzer-no-link) for the libFuzzer binaries, one without for the standalone
#    reproducers (so they link with no fuzzer runtime, also when SANITIZER_FLAGS is empty).
SA_FLAGS="$SANITIZER_FLAGS $DEBUG_FLAGS $SECT $CXXSTD $DEFS $INCS"
FUZZ_FLAGS="-fsanitize=fuzzer-no-link $SA_FLAGS"
compile "$OUT/fuzz" "$FUZZ_FLAGS" $ALL_TUS
compile "$OUT/sa" "$SA_FLAGS" $ALL_TUS
$CXX $SANITIZER_FLAGS $DEBUG_FLAGS -c "$SRC/mayhem/lsan_off.cc" -o "$OUT/lsan_off.o"
$CC $SANITIZER_FLAGS $DEBUG_FLAGS -c "$STANDALONE_FUZZ_MAIN" -o "$OUT/standalone_main.o"

objs() { local o="$1/reaper_reaper.cpp.o $1/mayhem_harnesses_host_stubs.cpp.o" t; for t in ${TUS[$2]}; do o="$o $1/$(echo "$t" | tr / _).o"; done; echo "$o"; }

# 2) Each harness, linked twice: libFuzzer binary + run-once standalone reproducer.
for h in "${!TUS[@]}"; do
  $CXX $FUZZ_FLAGS -c "$SRC/mayhem/harnesses/$h.cpp" -o "$OUT/$h.o"
  $CXX $SA_FLAGS -c "$SRC/mayhem/harnesses/$h.cpp" -o "$OUT/$h-sa.o"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS $LIB_FUZZING_ENGINE -fuse-ld=lld -Wl,--gc-sections \
      "$OUT/$h.o" $(objs "$OUT/fuzz" "$h") "$OUT/lsan_off.o" -o "$SRC/$h"
  $CXX $SANITIZER_FLAGS $DEBUG_FLAGS -fuse-ld=lld -Wl,--gc-sections \
      "$OUT/standalone_main.o" "$OUT/$h-sa.o" $(objs "$OUT/sa" "$h") "$OUT/lsan_off.o" -o "$SRC/$h-standalone"
done

# 3) Known-answer oracle (mayhem/test/sws_kat.cpp) with NORMAL flags: Base64 API, chunk
#    parser, playlist import, groove loader and snapshot loader against fixed expected values. mayhem/test.sh runs it.
TEST_FLAGS="-O1 $COVERAGE_FLAGS -ffunction-sections -fdata-sections $CXXSTD $DEFS $INCS"
compile "$OUT/test" "$TEST_FLAGS" $ALL_TUS
$CXX $TEST_FLAGS -c "$SRC/mayhem/test/sws_kat.cpp" -o "$OUT/sws_kat.o"
$CXX $COVERAGE_FLAGS -fuse-ld=lld -Wl,--gc-sections "$OUT/sws_kat.o" $OUT/test/*.o -o "$OUT/sws_kat"
