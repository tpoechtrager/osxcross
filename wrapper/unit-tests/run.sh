#!/usr/bin/env bash
#
# Builds the unit and driver tests of the wrapper and runs them.
#
# Usage: run.sh [--list] [--verbose] [-j N] [--no-fork]
#               [--color | --no-color] [--exclude=filter...] [filter...]
#        run.sh --help
#
# See README.md. The coverage of the tests is measured by coverage.sh.

dir=$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd) || exit 1
scriptName=run.sh
# shellcheck source=scripts/common.sh
. "$dir/scripts/common.sh"

usage() {
  cat <<'USAGE'
usage: run.sh [--list] [--verbose] [-j N] [--no-fork]
              [--color | --no-color] [--exclude=filter...] [filter...]
       run.sh --help

Builds the tests and runs them. The exit status is the one of the test
program: 0 if all tests pass.

  --list        list the selected tests and do not run them
  --verbose     write a line for each test that passes, too, and print the
                whole compiler commands of the build (V=1)
  -j N          run N tests at the same time, each in a process of its own,
                from 1 to 4096 (default: JOBS, else one for each processor)
  --no-fork     run the tests one after the other in the process of the
                test program, for a debugger
  --color       color the results, also if the output is not a terminal
  --no-color    no colors, also for a terminal
  --exclude=filter
                leave out the tests that the filter selects, also from those
                that the other filters select; may be given more than once
  filter        a part of a test name. Several filters select the tests that
                match any of them. A filter that ends with ':' selects a
                suite, as in 'compiler/arch:' or 'arch:'.

The build and the tests run in a clean environment.

USAGE
  usageVariables
}

for arg in "$@"; do
  case "$arg" in
    --help|-h) usage; exit 0 ;;
  esac
done

readRunnerOptions "$@"
setupEnvironment || exit 1
findMake || exit 1
build || exit 1
testEnvironment
exec env -i "${cleanEnv[@]}" "$dir/obj/unit-tests" "${runnerJobs[@]}" "$@"
