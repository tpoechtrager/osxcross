#!/usr/bin/env bash
#
# Builds the tests with Clang's source-based coverage, runs them and writes a
# report of the code of wrapper/src.
#
# Usage: coverage.sh [--output=DIR] [run.sh options] [filter...]
#        coverage.sh --help
#
# See README.md, "Coverage".

dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) || exit 1
scriptName=coverage.sh
# shellcheck source=scripts/common.sh
. "$dir/scripts/common.sh"

usage() {
  cat <<'USAGE'
usage: coverage.sh [--output=DIR] [--list] [--verbose] [--color | --no-color]
                   [filter...]
       coverage.sh --help

Builds the tests with Clang's source-based coverage, runs them, and writes a
report of the sources in wrapper/src to DIR (default: obj/coverage):

  report.txt        the summary of each file
  html/index.html   the sources with the counts of each line and branch
  coverage.lcov     the data in the format of lcov

The options and filters are those of run.sh, and --verbose also prints the
whole compiler commands of the build; the exit status is the one of the
tests. It needs a Clang as the compiler (CXX, or clang++ from the PATH)
and its llvm-cov and llvm-profdata (next to it, or LLVM_COV and
LLVM_PROFDATA), and a linker that knows --wrap (GNU ld, gold or LLD, so not
that of macOS).

USAGE
  usageVariables
  cat <<'VARIABLES'
  LLVM_COV, LLVM_PROFDATA           llvm-cov and llvm-profdata of the Clang
VARIABLES
}

coverageDir=
args=()

for arg in "$@"; do
  case "$arg" in
    --help|-h) usage; exit 0 ;;
    --output=*) coverageDir=${arg#--output=} ;;
    *) args+=("$arg") ;;
  esac
done

if [ -z "${CXX+x}" ]; then
  CXX=$(command -v clang++) || {
    echo "$scriptName: coverage needs a Clang (set CXX)" 1>&2
    exit 1
  }
fi

# Resolve CXX on the caller's PATH: in the clean PATH of the build, the name
# could find another compiler or none.
read -r -a compilerWords <<< "$CXX"
compilerPath=$(command -v "${compilerWords[0]}") || {
  echo "$scriptName: cannot find the compiler $CXX" 1>&2
  exit 1
}

# The wrapper programs write their data in Clang's way only if the linker
# accepts --wrap, which coverage-exec.cpp needs.
probe=$(mktemp -d "${TMPDIR:-/tmp}/coverage.XXXXXX") || exit 1
trap 'rm -rf "$probe"' EXIT
echo 'int main() { return 0; }' > "$probe/probe.cpp"

if ! "$compilerPath" "${compilerWords[@]:1}" -o "$probe/probe" \
     "$probe/probe.cpp" -Wl,--wrap=execvp -Wl,--wrap=raise 2>/dev/null; then
  echo "$scriptName: the linker of $CXX does not know --wrap, which the" \
    "coverage build needs (use GNU ld, gold or LLD, not the linker of" \
    "macOS)" 1>&2
  exit 1
fi

bindir=$(dirname "$compilerPath")
cov=${LLVM_COV:-$bindir/llvm-cov}
profdata=${LLVM_PROFDATA:-$bindir/llvm-profdata}

for tool in "$cov" "$profdata"; do
  [ -x "$tool" ] || {
    echo "$scriptName: $tool not found (LLVM_COV, LLVM_PROFDATA)" 1>&2
    exit 1
  }
done

coverageDir=$(mkdir -p "${coverageDir:-$dir/obj/coverage}" &&
              cd "${coverageDir:-$dir/obj/coverage}" && pwd) || exit 1
rm -rf "$coverageDir/raw" "$coverageDir/html"
mkdir -p "$coverageDir/raw" || exit 1

readRunnerOptions "${args[@]}"
setupEnvironment || exit 1
findMake || exit 1
# A name in CXX would not be found in the clean PATH.
cleanEnv=("CXX=$compilerPath ${compilerWords[*]:1}" "${cleanEnv[@]}")
build COVERAGE=1 || exit 1
testEnvironment

# One data file for each program would be a thousand files; the pool of %8m
# merges the data of a program into eight files. The wrapper binaries that
# the driver tests start write their data, too.
env -i "${cleanEnv[@]}" "LLVM_PROFILE_FILE=$coverageDir/raw/%8m.profraw" \
  "$dir/obj/unit-tests" "${runnerJobs[@]}" "${args[@]}"
status=$?

"$profdata" merge -sparse -o "$coverageDir/all.profdata" \
  "$coverageDir"/raw/*.profraw || exit 1

objects=("$dir/obj/unit-tests")

for variant in $("$makeProgram" --no-print-directory -s -C "$dir" \
                 print-variants); do
  objects+=(-object "$dir/obj/wrapper-$variant")
done

# Only the sources of the wrapper count, not the tests, the quirks or the
# system headers. The sources are listed by name, so the location of the
# checkout does not matter.
sources=()

while IFS= read -r file; do
  sources+=("$file")
done < <(find "$dir/../src" \( -name obj -o -name quirks \) -prune -o \
         -type f \( -name '*.cpp' -o -name '*.h' \) -print | sort)

common=("-instr-profile=$coverageDir/all.profdata" "${objects[@]}")

"$cov" report "${common[@]}" "${sources[@]}" > "$coverageDir/report.txt" ||
  exit 1
cat "$coverageDir/report.txt"
"$cov" show -format=html -output-dir="$coverageDir/html" \
  -show-branches=count "${common[@]}" "${sources[@]}" >/dev/null || exit 1
"$cov" export -format=lcov "${common[@]}" "${sources[@]}" \
  > "$coverageDir/coverage.lcov" || exit 1
echo "coverage: $coverageDir/report.txt, html/index.html, coverage.lcov"
exit $status
