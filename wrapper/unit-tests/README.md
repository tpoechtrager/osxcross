# Wrapper tests

Unit tests cover the wrapper's code. Driver tests run the wrapper in a separate process.

Both need a C++ compiler, GNU make and Python 3. They run without a macOS SDK or an OSXCross installation.

## Running the tests

`run.sh` builds the wrapper and the tests in `obj/` and runs all tests:

```sh
wrapper/unit-tests/run.sh
```

Test files in `tests/` generally follow the layout of `src/`, for example `programs/xcode/xcrun.cpp` in both directories.  
Tests for the compiler wrapper (`src/main.cpp`, `src/tool-name.cpp`, `src/commandopts.cpp`, `src/target.cpp`) are grouped by topic in `tests/compiler/`.

Test names start with the file path relative to `tests/`, with `.cpp` omitted, followed by the test description.  
For example, `compiler/arch: one -arch` is in `tests/compiler/arch.cpp`. Pass part of a name to `run.sh` to filter tests.

```sh
wrapper/unit-tests/run.sh plist             # all tests with "plist" in the name
wrapper/unit-tests/run.sh compiler/         # all tests in tests/compiler/
wrapper/unit-tests/run.sh compiler/arch:    # all tests in tests/compiler/arch.cpp
wrapper/unit-tests/run.sh --verbose xcrun   # also list each test that passes
wrapper/unit-tests/run.sh --exclude=framework:  # all tests except those of tests/framework.cpp
```

`--verbose` also prints the whole compiler commands of the build, as `V=1` does; a `V` set in the environment wins.

By default, the tests run in parallel, each in its own process. Use `-j1` to run one test at a time.  
Use `--no-fork` to run them in a single process for debugging. `run.sh --help` lists all options.

On failure, the runner writes the failures to `obj/unit-tests-failures.log` and keeps the temporary directory.

On macOS, the system checks every new program before it starts it. Under load the check can fail,
and the system ends the program with SIGKILL. The harness then starts the wrapper again.

`coverage.sh` writes a [coverage report](#coverage) for the wrapper.  
`scripts/mutate.sh` introduces bugs into the wrapper to check whether the tests catch them.

## Writing tests

```cpp
TEST("what is checked") {
  CHECK_EQ(parseOSVersion("10.13.6").patch, 6);
}
```

`CHECK` records a failure and continues. `REQUIRE` stops on failure, and `FAIL(text)` fails and stops the test.  
`SKIP(text)` marks a test as skipped and stops it. `CHECK_EQ` prints both values on failure.  
In a loop, `ut::Context context("row 3");` adds the row to each failure.

`ut::tmpDir()` returns a per-test directory that is kept on failure. Use `ut::writeScript()` to create test programs.  
This avoids relying on paths such as `/bin/true`, which may be missing on some systems.

`ut::ScopedEnv`, `ut::ScopedCwd` and `ut::CaptureStderr` temporarily change the environment or directory, or capture stderr.  
`EXPECT_EXIT(code, "stderr part") { ... };` runs a block in a child process and checks how it ends.

**Expected values.** Never copy them from the wrapper's output. Use independent references such as  
Python's `json` and `plistlib`, Clang and GCC, or Apple's tools.  
Documentation and source comments can also describe the intended behavior. If sources disagree, follow Apple's tools.

**Known bugs.** Test the correct behavior and use `TEST_XFAIL` to mark the failure as expected.

```cpp
TEST_XFAIL("SDK names such as macosx27.3 are not resolved", "what is checked") { ... }
```

The marker says briefly what is wrong, or names the GitHub issue (`#123`). Once the bug is fixed, the runner reports xpass and fails.  
Change `TEST_XFAIL` to `TEST` in the commit that fixes the bug.

For a platform limitation, skip the check on that platform and explain why in a comment.

## Driver tests

`driver::Installation` creates an installation for the test with a link to the wrapper, fake SDKs and optional fake compilers.  
The driver test runs the wrapper there. `Flavor` selects a wrapper build from the `Makefile` by build flavor and SDK.

```cpp
driver::Installation inst(driver::Flavor::STABLE_SDK_10_13);
const driver::Run run = inst.run("x86_64-apple-darwin17-clang++", {"-c", "a.cpp"});
checkSucceeded(run);
CHECK(run.has("-stdlib=libstdc++"));
CHECK_EQ(run.env("COMPILER_PATH"), inst.binDir());
```

`inst.run()` is a dry run. The wrapper reports the compiler, its arguments and its environment, then exits.

`inst.exec()` runs a program normally. Use it with tool probes, which are fake tools that print the arguments they receive.

For dry runs, `framework/harness.cpp` configures `src/main.cpp` through three environment variables.  
It sets `OSXCROSS_UNIT_TEST=2`, `OSXCROSS_PROG_NAME` and `OSXCROSS_UNIT_TEST_OUTPUT`.

The compiler tests share the checks in `tests/compiler/compiler.h`.

## Fixtures

`make` runs `scripts/gen-fixtures.py` to generate test data in `obj/data`, including JSON and plist cases with expected values.  
Other fixtures include response files, synthetic SDKs from 10.6 to 27.3, fake Clang versions and tool probes.

Add shared cases to the corresponding generator in `scripts/fixtures/`.  
Use `Installation` or `ut::writeScript()` for test-specific fixtures such as a fake GCC of a particular version.

## Real data

Clang tests pass the wrapper's arguments to `clang -###` and check the resulting commands.  
They look for Clang in `PATH` by default, or in the bin directory set by `OSXCROSS_TEST_CLANG`.  
If that directory also contains `ld64.lld`, the tests link Mach-O files.

Set `OSXCROSS_TEST_TARBALLS=<dir>` to test `xcodebuild -version -sdk` with real SDK tarballs.  
The tests compare its output with metadata read by Python. Tests skip when the required tools or tarballs are missing.

## Coverage

`coverage.sh` needs Clang (`CXX`, or `clang++` in `PATH`) with `llvm-cov` and `llvm-profdata` beside it.  
It also needs a linker with `--wrap` support, which the macOS linker lacks.

It writes `report.txt`, `html/index.html` and `coverage.lcov`.

The report shows code paths that no `Makefile` variant reaches as uncovered.  
Processes killed by an external signal contribute no coverage data.

## Style

The framework and tests use C++11 and follow [the wrapper's coding style](../CODING_STYLE.md).  
`wrapper/check_coding_style.sh` checks them together with `src/`.
