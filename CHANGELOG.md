# Changelog

All notable changes to OSXCross, newest first.

## v3.2.2

### Added

- wrapper: `-Xarch_<arch>` sets options for individual architectures in a Clang universal build.
  - Use `-Xarch_<arch>` with `-mmacos-version-min=<version>` or `-mtargetos=macos<version>` to set  
    an architecture's deployment target. For example,  
    `-arch x86_64 -arch arm64 -mmacos-version-min=10.13 -Xarch_arm64 -mmacos-version-min=13.0`  
    builds x86_64 for macOS 10.13 and arm64 for macOS 13.0.
  - With Clang 16 or later:
    - `-Xarch_<arch> -stdlib=<library>` lets you select a C++ library for each architecture.  
      For example,  
      `-arch x86_64 -arch arm64 -Xarch_x86_64 -stdlib=gcc-libstdc++ -Xarch_arm64 -stdlib=libc++`  
      uses libstdc++ for x86_64 and libc++ for arm64. Older Clang versions require the same C++  
      library for all architectures.
    - `-stdlib=gcc-libstdc++` now works with more than one architecture. Before, it limited the build  
      to the first one.
  - With GCC (OSXCross extension), `-Xarch_<arch>` applies the option only if `<arch>` matches  
    GCC's target architecture.

  See [Universal binaries](docs/using/toolchain.md#universal-binaries).
- `osxcross-macports` supports macOS 27. MacPorts no longer has x86_64 packages for macOS 27.

### Changed

- The user documentation was rewritten and updated to the current behavior.  
  New pages:  
   - [`docs/building/osxcross.md`](docs/building/osxcross.md)
   - [`docs/using/toolchain.md`](docs/using/toolchain.md)
   - [`docs/using/wrapper.md`](docs/using/wrapper.md)
- `build_compiler_rt.sh` prints an error on macOS hosts instead of exiting without a message.
- wrapper:
  - The methods of `Target`, which builds the compiler command, are split into one file for each  
    part in `wrapper/src/driver/target/`: the compiler, Clang, GCC, the architectures, the SDK,  
    the C++ library, MacPorts and the checks of removed features and old versions. The compiler  
    command stays the same.
  - With Clang, `-Xarch_<arch>` followed by `-arch`, `-m32`, `-m64`, `-target`, `-target=` or  
    `--target=` is an error. Include paths after `-Xarch_<arch>`, such as  
    `-Xarch_x86_64 -I/usr/include`, get the warning about host paths.
  - With Clang, a deployment target below the minimum of an architecture is raised for that  
    architecture, for example to 11.0 for arm64.
  - `xcrun`: `-h`, `--help` and a call without arguments now name OSXCross's `xcrun` and link to  
    its documentation, besides Apple's manual page.
  - `xcodebuild`: `-help`, `-usage` and a call without an action now name OSXCross's stub and link  
    to its documentation.

### Fixed

- wrapper:
  - `-nostdlib`, `-nodefaultlibs` and `-nostdlib++`, also after `-Xarch_<arch>`, turn off the  
    libraries that OSXCross links for `-stdlib=gcc-libstdc++` and for GCC with libc++. Before, these  
    libraries were still linked.
  - `clang` compiles C++ files with the selected C++ library. It now gets `-stdlib=` and  
    `-nostdinc++` like `clang++`. Before, Clang also added the headers of its default library, and  
    the compile failed with `-stdlib=gcc-libstdc++`, with the libstdc++ of an SDK and with a Clang  
    that has its own libc++ headers.
  - With Clang, each architecture of a universal binary gets its own deployment target.  
    With a default of 10.13, `-arch x86_64 -arch arm64` built both for 11.0. x86_64 now gets 10.13.

## v3.2.1

### Added

- wrapper:
  - A test suite for the wrapper in [`wrapper/unit-tests`](wrapper/unit-tests/README.md), with unit
    and driver tests.  
    At the time of writing, 869 tests cover 97.6 % of the wrapper's lines and 93.2 % of its branches.  
    They require a C++ compiler, GNU make and Python 3 and run without a macOS SDK or an OSXCross build.
    - `wrapper/unit-tests/run.sh` builds the wrapper and tests, then runs each test in its own process.  
      In parallel, the tests run in a few seconds. Use `-j` to set the job count (one per processor by default).
    - Unit tests cover the wrapper's code, including response-file handling and argument parsing.  
      They also check how the wrapper reads plist and JSON files.
    - Driver tests run the wrapper in a temporary installation with fake compilers and SDKs.  
      They check the arguments and environment passed to Clang and GCC across all build flavors,  
      using SDK fixtures from 10.6 to 27.3.
    - Additional tests check the wrapper's arguments with Clang (from `PATH` or the `OSXCROSS_TEST_CLANG` directory).  
      Set `OSXCROSS_TEST_TARBALLS` to check the metadata the wrapper reports for real SDK archives.
    - `coverage.sh` writes a coverage report. `scripts/mutate.sh` introduces bugs into the wrapper  
      and checks that the tests catch them.
    - The tests run on Linux, macOS, FreeBSD and OpenBSD.
  - `-mtargetos=macos<version>` and `-mtargetos=macosx<version>` set the deployment target, as with  
    Clang: they cannot be combined with `-mmacosx-version-min` or a `-target` for `macos`, and they  
    win over `MACOSX_DEPLOYMENT_TARGET`. Previously, every compile with `-mtargetos=` failed. With  
    GCC, the option is an extension of OSXCross and prints a warning.
  - The version in a target triple given with `-target` or `--target=`, as in  
    `x86_64-apple-macosx13`, sets the deployment target, in the same order as Clang. A triple for  
    another OS, such as `arm64-apple-ios17`, is an error. GCC accepts `-target` as well, as an  
    extension of OSXCross that prints a warning.
  - `-stdlib=gcc-libstdc++` selects the libstdc++ of `./build_gcc.sh`, like `clang++-gstdc++` and  
    `-foc-use-gcc-libstdc++`. It is an extension of OSXCross and prints a warning.

### Changed

- The user documentation moved from the repository root to `docs/`.
- `build_clang.sh`: updated Clang to 23.1.6.
- wrapper:
  - `-darwin-target-variant` and `-darwin-target-variant-triple` (Mac Catalyst) are now ignored with  
    a warning, since Mac Catalyst is not supported.
  - GCC with several `-arch` options still compiles for the last one only, but now says so: "gcc can  
    compile for one architecture only: using the last '-arch arm64'".
  - `-stdlib=` and `-foc-use-gcc-libstdc++` now win over the C++ library in the program name, as in  
    `o64-clang++-libc++ -stdlib=libstdc++`; the last one given counts. Previously, the wrapper  
    ignored them with a warning.
  - With the libstdc++ of `./build_gcc.sh`, Clang now builds for the first of several `-arch`  
    options and prints a warning, instead of stopping with an error.
  - `pkg-config`: A `.pc` file in your own path (`OSXCROSS_PKG_CONFIG_PATH`, or `PKG_CONFIG_PATH`  
    with `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES`) now wins over one with the same name from the  
    installed MacPorts packages. (#132)
  - `sw_vers`: Prints the patch level of the version when it is not 0, as in `10.13.6`, and  
    `Mac OS X` as `ProductName` before 11.0. Also accepts the options in the form `--productName`  
    and `--productVersionExtra`.

### Fixed

- wrapper:
  - `xcrun -sdk` and `xcodebuild -sdk` accept the name of an SDK, such as `macosx15.4`, as Apple's  
    tools do, and use the installed SDK of that name. `xcrun` and the `as` of the `llvm` flavor also  
    take such a name from `SDKROOT`. Previously, the name was taken for a directory and the call  
    failed.
  - GCC now checks `-arch`, `-m32` and `-m64` against the architectures it was built for, not those  
    of Clang. `o64-gcc -arch arm64` with a GCC without arm64 now reports "architecture 'arm64' is  
    not supported!" instead of "cannot execute '.../arm64-apple-darwin23.5-base-gcc'".
  - `-arch i486`, `-arch i586` and `-arch i686` work again and are treated as `i386`, with a warning  
    such as "'-arch': 'i686' != 'i386'". The same goes for these names in `-target` and in program  
    names. Previously, they were rejected as not supported.
  - A compile with a target triple, as in `oa64-clang --target=x86_64-apple-macosx13 -c foo.c`, now  
    builds for the architecture of the triple and links with the linker of OSXCross. Previously, it  
    built for the architecture of the program name, arm64 here, and Clang took the `ld` of the  
    system.
  - `-m64` now keeps arm64 and arm64e, as with Clang: `oa64-clang -m64` compiles for arm64, not for  
    x86_64 (#443). `-m32` with arm64 is an error, since macOS has no 32-bit ARM. With `-arch`,  
    `-m32` and `-m64` have no effect, as with Clang and GCC; GCC warns about a conflict such as  
    `-arch x86_64 -m32`.
  - A program name that is no target, such as `mips-apple-darwin24.4-clang`, now gives an error that  
    says why, such as "unknown architecture 'mips'", instead of only "while detecting target". The  
    aliases such as `o64` and `oa64` now also work with `cc`, `c++` and the programs of the wrapper,  
    as in `o64-cc` and `oa64-xcrun`.
  - With Clang 14 or later, Clang again reports unused options of the user with `clang++-libc++`,  
    `clang++-gstdc++` and `OSXCROSS_MP_INC=1`, so `-Werror` with an unused option, such as  
    `-Wl,-dead_strip` with `-c`, fails as it does without the wrapper. With the `llvm` flavor,  
    compiling a header with `-Werror` no longer fails because of `-fuse-ld=lld`.
  - With Clang before 17 and SDK 14 or later, `__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__` now has  
    Clang's value for deployment targets below 10.10, such as `1090` for 10.9, not `100900`.
  - `osxcross-env`: No longer aborts when `PATH` is not set; it warns and prints a `PATH` with only  
    the `bin` directory of OSXCross. On OpenBSD, it now also shows the `setenv` hint for a C shell.
  - `pkg-config`: No longer warns about `PKG_CONFIG`, which build tools set to the program they run.  
    Tools that read standard error together with the output took the warning for a compiler option  
    and failed. The other `PKG_CONFIG_*` variables are still ignored with a warning.
  - `pkg-config`: Also searches `share/pkgconfig` of the installed MacPorts packages, so packages  
    such as `xorg-xorgproto` are found. (#249)
  - `clang++-gstdc++` and `-foc-use-gcc-libstdc++` now work with a GCC built with  
    `--with-gcc-major-version-only`, whose headers are in `include/c++/16`. Previously, they failed  
    with `cannot find libstdc++ headers`.
  - With an SDK that has libstdc++ (up to 10.13), the C++ headers for the architecture now match the  
    `-arch` of the compile. Previously, `x86_64-apple-darwin10-clang++ -arch i386` used the x86_64  
    `c++config.h`, and `i386-apple-darwin10-clang++` looked for a directory that the SDK does not  
    have.
  - The warning about include paths of the host, such as `/usr/include`, now also covers  
    `-idirafter`, `-iquote`, `-iframework` and `-F`, in all their spellings.  
    `OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1` silences these warnings as well.
  - `g++-libc++` now links programs that use `thread_local` with GCC 12 or later. Previously, they  
    failed with `undefined symbol: __emutls_get_address`. GCC before 12 still cannot link them,  
    since it has no `libemutls_w.a`.
  - `xcrun --show-sdk-version` and `xcodebuild -version -sdk <sdk>` now fail with  
    `unable to lookup item 'SDKVersion' in SDK '<path>'` for an SDK of unknown version, instead of  
    printing `0.0`.
  - Plists that are not valid UTF-8 are now rejected, and binary plists allow 64 nested containers,  
    as XML plists do.
  - `-nostdinc++`, `-nostdlibinc` and `-nostdinc` now also keep out the C++ headers that the wrapper  
    adds, with Clang and `g++-libc++`. This lets you use your own C++ library, such as a libc++  
    built from source. Previously, the mix failed, for example with  
    `use of undeclared identifier 'strcmp'`.


## v3.2.0

### Added

- Support for the [OSXCross Open SDK](https://github.com/tpoechtrager/osxcross-open-sdk):  
  a macOS SDK built from open source only, an alternative to Apple's proprietary SDKs.  
  Its project page describes what it has and what it lacks, and has the downloads. Highlights:

  - Nothing in the Open SDK comes from an SDK made by Apple.
  - It builds C, C++, Objective-C and Swift without `Foundation`, GCC with C++ and Fortran,  
    and Rust crates such as `winit`, `wgpu` and `wry`.
  - It is made for many macOS releases, as a full SDK and as a smaller core SDK; the old releases  
    also have i386 and libstdc++.
  - It is not a full replacement for Apple's SDKs: it has no headers of `Foundation`, `AppKit` and  
    the other frameworks without public source, so most GUI applications do not build with it.
  - `build.sh` finds the archives of the Open SDK, `MacOSX<VER>-open-sdk-<hash>.tar.xz` and  
    `MacOSX<VER>-open-core-sdk-<hash>.tar.xz`. If `tarballs/` has both for the selected version,  
    the build stops and names them.
  - `build.sh` builds libtapi for the Open SDK of every macOS release. The Open SDK has only `.tbd`  
    stubs, also for the old releases whose SDKs from Apple have dylibs.

### Changed

- `osxcross-macports`: When a mirror fails, the next one is tried. `OSXCROSS_MACPORTS_MIRROR=<mirror>`  
  turns this off ([#488](https://github.com/tpoechtrager/osxcross/pull/488), Jack Greiner).

### Fixed

- `build_gcc.sh`: With an SDK without the headers of `CoreFoundation`, such as the core Open SDK, GCC failed to build  
  for SDK 10.12 and later with the flavors `stable` and `latest`: libsanitizer includes `CoreFoundation/CFBase.h`.  
  libsanitizer is now left out for such SDKs, as it already was with the flavor `llvm`.
- `osxcross-macports`: With curl, installs from packages.macports.org failed with  
  "no suitable version found" ([#488](https://github.com/tpoechtrager/osxcross/pull/488), Jack Greiner).
- `osxcross-macports`: Now requires `rev`. Previously, packages were installed without their  
  dependencies when `rev` was missing ([#488](https://github.com/tpoechtrager/osxcross/pull/488), Jack Greiner).

## v3.1.3

### Added

- wrapper: The compiler wrapper now reads response files (`@file`), so options such as `-arch`,  
  `-isysroot` and `-mmacosx-version-min` take effect when build systems like CMake and Ninja put  
  them in a file to stay within command-line length limits. After expanding a response file, the  
  wrapper passes all arguments to the compiler in a single temporary response file.
  - With the `llvm` flavor, the `as` and `ld` shims also read response files. This lets `as` honor  
    `-o` in the file and lets `ld` handle options such as `-macos_version_min` and `-ld_classic`  
    before invoking `ld64.lld`.
  - This implementation has limitations that are unlikely to affect typical macOS cross-builds:
    - The wrapper passes UTF-16 response files and FIFOs through to Clang and `ld64.lld`. It does  
      the same for GCC response files that GCC 14 and GCC 15 interpret differently. In each case,  
      it prints a warning, and options in the file do not affect the wrapper.
    - The wrapper rejects Clang response files when `--rsp-quoting=windows` or `--driver-mode=cl`  
      selects Windows quoting.

    These limitations can be addressed if they turn out to affect real builds.

### Fixed

- wrapper: Darwin versions 20 to 22 without a minor version, such as `darwin22` in  
  `x86_64-apple-darwin22-clang`, were parsed wrong. The wrapper then looked for `MacOSX13.-1.sdk`  
  and stopped with "cannot find macOS SDK".

## v3.1.2

### Added

- wrapper: `xcodebuild`: Answers SDK queries. `xcodebuild -version -sdk <sdk> [<key>]` prints the  
  value of a key such as `Path` or `SDKVersion`; without a key, it lists all of the SDK's metadata.  
  Together with `xcodebuild -license check`, which now succeeds, `qmake` should work with OSXCross.  
  `qmake` calls `/usr/bin/xcrun` and `/usr/bin/xcode-select` by absolute path, so these must exist.

### Changed

- Build scripts now require GNU sed (`gsed`) on macOS hosts.
- wrapper: `xcrun`: When given several query options, such as `--show-sdk-path` and  
  `--show-sdk-version`, `xcrun` runs only the last query and uses the last `-sdk` option.
- wrapper: When an SDK is missing, the error reports which option or environment variable selected  
  its path, for example `cannot find macOS SDK (expected in: /x, from SDKROOT)`.
- wrapper: Deployment targets below macOS 10.6, including 10.5 patch releases such as 10.5.8, now  
  get the same warning with every compiler:  
  `deployment targets below macOS 10.6 are unsupported; the resulting binaries may not work`.  
  Previously, GCC and Clang with GCC's libstdc++ stopped with an error, and 10.5 patch releases got  
  no warning. For cctools-based flavors, a note adds that the linker may abort with an assertion.  
  `OSXCROSS_NO_10_5_DEPRECATION_WARNING` suppresses both. For older macOS versions, the  
  `osxcross-1.1` branch is still available and maintained.
- wrapper: `xcodebuild`: `-version` now reports Xcode 26.6 (build 17F113) instead of 11.0.0. The SDK  
  for `-version -sdk` comes only from `-sdk`; `SDKROOT` is not used. Unknown SDK keys print nothing.  
  An unknown option, a second `-sdk` with a value or an SDK that cannot be found ends with status  
  64, as with Apple's xcodebuild.
- wrapper: `xcrun`: Follows Apple's command-line handling more closely. Extra arguments after  
  `-f <tool>` or after a query such as `--show-sdk-path` are rejected, as is a call with neither a  
  tool nor a query, such as `xcrun -sdk macosx`. Usage errors exit with status 64. The tool name no  
  longer has to follow `-f` directly: `xcrun -f -sdk macosx clang` finds `clang`. `xcrun --version`  
  and `xcrun -h` no longer need an SDK.

### Fixed

- wrapper: `xcrun`: `-sdk` accepts any SDK directory, including a relative path or a directory not  
  named `MacOSX*.sdk`. Previously, such a directory was rejected with `'-sdk': expected macOS SDK`.
- wrapper: SDKs before 11.0, which have no `SDKSettings.json`, now get their version from  
  `SDKSettings.plist`. Previously, it came only from the directory name, so an SDK directory with  
  another name, such as a plain `MacOSX.sdk`, had no version and could not be used. An invalid  
  version in either file, such as `10.9beta`, is now ignored, and the next source is used.
- wrapper: `xcrun`: Skips non-executable target-prefixed files when looking up a tool by name.
- wrapper: On OpenBSD, tools can now be invoked using a relative path such as `bin/o64-clang`.
- wrapper: `as`: With the `llvm` build flavor, the `as` shim, which invokes Clang to assemble GCC's  
  output, now uses GCC's SDK. Previously, it chose the SDK itself: after `gcc -isysroot` it  
  assembled with another SDK, and an invalid `SDKROOT` that GCC ignored made the call fail.

## v3.1.1

### Added

- wrapper: Optional check against the SDK's minimum deployment target, enabled by setting  
  `OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET`. Deployment targets below `MinimumDeploymentTarget` in  
  `SDKSettings.json` (e.g. 12.0 for SDK 27.3) are then rejected. SDKs before 11.0 do not state a  
  minimum; for them, the wrapper prints a warning instead.

### Changed

- `build.sh`: The default deployment target is now set with `DEFAULT_DEPLOYMENT_TARGET`, and  
  `osxcross-conf` prints it as `OSXCROSS_DEFAULT_DEPLOYMENT_TARGET`.
- wrapper: Deployment targets with a patch level, such as `-mmacosx-version-min=27.3.1` with SDK  
  27.3, are now accepted. The upper limit is the SDK's `MaximumDeploymentTarget` from  
  `SDKSettings.json` (27.3.99 for SDK 27.3). SDKs before 11.0 have no `SDKSettings.json`; for them,  
  the limit is the SDK version with patch level 99 (10.13.99 for SDK 10.13).

### Fixed

- wrapper: When the wrapper looks for the compiler or another tool in `PATH`, it now skips  
  directories and files that are not executable, as a shell does.
- wrapper: `pkg-config` no longer joins a user-set sysroot and the MacPorts sysroot with `:`. This  
  happened when MacPorts packages were installed and `OSXCROSS_PKG_CONFIG_SYSROOT_DIR` (or  
  `PKG_CONFIG_SYSROOT_DIR` with `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES`) was set, and it produced  
  broken `-I` and `-L` flags. The user's sysroot is now used as is, and the MacPorts packages are  
  not added.
- wrapper: With the `llvm` build flavor, the `as` shim, which invokes Clang to assemble GCC's  
  output, now gets the full deployment target, such as 10.6.1. Previously, it got only 10.6, which  
  the object files then recorded. Linked executables were not affected.
- `build.sh`: Heading underlines in the build banner did not always match the length of the heading.

### Removed

- wrapper: The environment variable `OSXCROSS_ENABLE_WERROR_IMPLICIT_FUNCTION_DECLARATION`. Clang 16  
  and later, like Apple Clang, already reject implicit function declarations in C99 and later modes.
- wrapper: The fixed minimum deployment target of 10.4.

## v3.1.0

### Added

- Support for the macOS 27.2 and 27.3 SDKs.
- `build_gcc.sh`: `GCC_FAST_BUILD=1` builds GCC without host optimization, debug information and  
  checking, for faster builds.
- `build_gcc.sh`: optional download of GCC's build prerequisites. The script asks first (default:  
  no); `DOWNLOAD_GCC_PREREQUISITES=1` downloads them without asking  
  ([#403](https://github.com/tpoechtrager/osxcross/issues/403)).
- `build_compiler_rt.sh`: support for Clang 24 (main).

### Changed

- `latest` flavor: updated to cctools 1035.1.102 and ld64 957.1.
- `build_clang.sh`: updated Clang to 23.1.5.
- `build_apple_clang.sh`: support for Apple Clang 23, now the default.
- `build_compiler_rt.sh`: Clang 23 uses `release/23.x` instead of `main`.
- Clang, GCC and SDK packaging instructions moved to `README.BUILD-CLANG.md`, `README.BUILD-GCC.md`  
  and `README.SDK.md`.
- `build.sh` warns if a macOS 27 SDK is used with an `ld64.lld` older than 23.1.3.
- macOS hosts: the `stable` and `latest` flavors use the system libxar and no longer build xar  
  ([#331](https://github.com/tpoechtrager/osxcross/pull/331)).

### Fixed

- `build.sh` now defaults to macOS 10.13 with 13.x SDKs and macOS 12.0 with 27.x SDKs, instead of a  
  target below those SDKs' minima ([#449](https://github.com/tpoechtrager/osxcross/issues/449)).
- `build_gcc.sh` now passes the selected deployment target to GCC runtime builds and overrides the  
  libgcc/CRT minimum versions where supported by GCC's makefiles  
  ([#485](https://github.com/tpoechtrager/osxcross/issues/485)):
  - `libgcc_s.1.dylib` is linked for at least macOS 10.7 (ld64 needs that for  
    `-reexported_symbols_list`) and not built with SDKs older than 10.7.
  - The arm64 `libgcc` honors the deployment target instead of a fixed macOS 11.0, while retaining  
    the architecture's minimum of 11.0.
- `gen_sdk_package.sh` packaged an SDK several times if Xcode contains aliases of it  
  ([#402](https://github.com/tpoechtrager/osxcross/issues/402)).
- `gen_sdk_package.sh` did not find the `MacOSX*.pkg` SDKs of Xcode 3.2.x ("No SDK found").

### Removed

- Support for the macOS 10.16 SDK (only used by Xcode 12 betas; it no longer worked since darwin20  
  maps to macOS 11). This also fixes SDK 11.0 installed as `MacOSX11.sdk`, which was not found.

### Compiler wrapper

The wrapper was refactored extensively. The user-visible changes are listed below.

**Option parsing**

- The OSXCross wrapper now recognizes Clang and GCC options that take one or more following  
  arguments as values. It needs this information to distinguish those values from options that  
  configure the wrapper itself. For example, in `-o -resource-dir`, `-resource-dir` is the output  
  file name for Clang or GCC, not an option to configure Clang's resource directory. Previously, the  
  wrapper interpreted it as an option and failed with a missing-value error. These options and their  
  values are now passed to Clang or GCC unchanged. This also covers multi-value options such as  
  `-sectcreate`; arguments after `--` are passed on without further parsing.
- Options passed through `-Xclang`, `-Xlinker`, `-Xassembler`, `-Xpreprocessor`, `-Xanalyzer`,  
  `-Xopenmp-target` and `-Xarch_<arch>` are forwarded with their values.
- The wrapper rejects `-stdlib=`, `-isysroot`, `--sysroot` and certain header/setup options after  
  `-Xarch_<arch>`, with an explanation that these settings apply to all architectures.
- Clang's other spellings of the wrapper's options are recognized too: `--stdlib`, `--language`,  
  `--include-directory`, `--compile`, `--preprocess`, `--assemble`, `--dependencies` and  
  `--user-dependencies`. They use the same setup and validation as their short spellings.
- The longest matching option name wins; `-isystem-after <dir>` is no longer parsed as `-isystem`  
  with the value `-after`.

**SDK selection**

- The wrapper selects the SDK by the following priority, regardless of argument order:
  1. `-isysroot` (the last one wins)
  2. `--sysroot` (the last one wins)
  3. `SDKROOT`, if it is an absolute path to an existing directory other than `/` (other values such  
     as `macosx` are ignored)
  4. `OSXCROSS_SDKROOT`
  5. the SDK installed by `build.sh`
- The selected SDK is now used consistently for compiler arguments and for the wrapper's  
  deployment-target, architecture and C++ library checks. Previously, an SDK override could change  
  the headers used by Clang while those checks still used the installed SDK; GCC continued to use  
  the installed SDK altogether.
- `osxcross-conf`, `osxcross-man`, `sw_vers` and the `ld` shim now honor `SDKROOT` directly, in  
  addition to `OSXCROSS_SDKROOT`, without requiring a call through `xcrun`.
- `xcrun --show-sdk-path` and `--show-sdk-version` now report the currently selected SDK, including  
  selections through `-sdk`, `SDKROOT` or `OSXCROSS_SDKROOT`, instead of the SDK found at startup.  
  `-sdk` takes precedence; a set `SDKROOT` takes precedence over `OSXCROSS_SDKROOT`. An empty  
  `SDKROOT`, `/`, `macosx` or `macosx.internal` selects the default SDK and clears  
  `OSXCROSS_SDKROOT`.
- An empty `OSXCROSS_SDKROOT` counts as not set; before, every compiler call failed with  
  `cannot find macOS SDK (expected in: )`. An empty `-isysroot` or `--sysroot` is an error.
- `OSXCROSS_SDK_SEARCH_DIR` (undocumented) is removed. The wrapper stops with an error if it is  
  nonempty; use `OSXCROSS_SDKROOT` instead.

**SDK version**

- The version is read from the SDK's `SDKSettings.json` (SDKs 11.0 and later), as Apple's clang and  
  xcrun do. Xcode's `MacOSX.sdk` and SDKs named only after their major version (`MacOSX15.sdk`) now  
  work and get their exact version. If the file has no usable version, the wrapper falls back to the  
  directory name, as for older SDKs.
- If neither has a version, the wrapper stops with a clear error instead of  
  `targeted macOS version must be <= 0.0.0 (SDK)`.
- A `MacOSX.sdk` symlink to a versioned SDK no longer reports 0.0.
- Darwin targets with a two-digit minor version are read correctly: `darwin24.10` is macOS 15.10,  
  not 15.1.

**Clang's intrinsic headers**

- If the headers are not in one of the known directories, the wrapper asks the compiler  
  (`clang -print-resource-dir`). This fixes compilers whose `bin/clang` is a wrapper script or lives  
  in another prefix than its headers ([#342](https://github.com/tpoechtrager/osxcross/issues/342),  
  [#136](https://github.com/tpoechtrager/osxcross/issues/136)).  
  `OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1` skips the known directories. The lookup now  
  also runs on macOS hosts.
- Gentoo's clang layout (`/usr/lib/llvm/<version>`) is known  
  ([#487](https://github.com/tpoechtrager/osxcross/pull/487), Leah Anderson).
- `-foc-intrinsic-path` accepts absolute paths and paths relative to the compiler's `bin` directory.
- The headers are not added if `-resource-dir`, `-nostdinc` (including `--no-standard-includes`) or  
  `-nobuiltininc` is given; these decide which builtin headers clang uses.
- A resource directory named `64bit` is no longer read as clang 64.

**GCC's libstdc++ (`clang++-gstdc++`, `-foc-use-gcc-libstdc++`)**

- `-femulated-tls` is the default, to match the TLS ABI of GCC's libstdc++; `-fno-emulated-tls`  
  turns it off.
- With GCC runtimes providing `libemutls_w.a`, the system unwinder is used instead of `libgcc_eh`.  
  `libemutls_w` (and `libheapt_w`, if present) is linked  
  ([#484](https://github.com/tpoechtrager/osxcross/issues/484)).
- `clang++-gstdc++` now locates GCC's headers and runtime libraries relative to the OSXCross  
  installation instead of deriving their location from the SDK path. Selecting an SDK outside  
  `target/SDK` no longer makes it look for GCC in the wrong directory.
- GCC with libstdc++ no longer gets a useless `-isystem <SDK>`.

**`llvm` flavor: `as` and `ld`**

- `as` ran `xcrun clang` from `PATH`. Without `target/bin` in `PATH` it failed, with another  
  OSXCross in `PATH` it used that one, and without `-arch` it assembled for the default architecture  
  instead of the one in its name. It now runs the matching `<triple>-clang` directly.
- `as` now honors `SDKROOT` and preserves `OSXCROSS_SDKROOT` when `SDKROOT` is unset, using the same  
  environment-selection rules as `xcrun`. A nested `xcrun` keeps the SDK selected by the outer  
  `xcrun -sdk` invocation.
- `ld` passes `-syslibroot` with the SDK the compiler wrapper would use; without it, linking failed  
  with `library not found for -lSystem`.
- The SDK version in `-platform_version` comes from `-sdk_version` or the SDK given with  
  `-syslibroot`. `-sdk_version` is no longer passed on to `ld64.lld`, which ignored it.
- Without a deployment target, `ld` uses the build default (or the SDK version if no build default  
  exists), raised to the architecture's minimum, as in the compiler wrapper. An empty or invalid  
  `MACOSX_DEPLOYMENT_TARGET` counts as not set; before, `ld64.lld` failed.
- `ld -v` with further arguments printed the version but did not link.
- `-ld_classic` and `-ld_new` are dropped; `ld64.lld` read them as `-l<library>`.
- `-fuse-ld=lld` is only added when linking, so `-M`, `-MM`, `-fsyntax-only`, `--analyze` and  
  `-emit-ast` work with `-Werror`.

**Other changes**

- If a program cannot be started, the wrapper says why: `cannot execute '<path>': <reason>`. If it  
  cannot find its own directory, it prints an error instead of aborting.
- Started through a symlink outside the installation, the wrapper now finds the installation on  
  macOS and OpenBSD hosts too.
- `OCDEBUG=0` and negative values turn off all debug output. Before, the `as` and `ld` shims printed  
  debug output whenever `OCDEBUG` was set.
- On macOS hosts, the wrapper no longer links against CoreServices.
- The Cygwin code is removed (Cygwin has not been supported since v1.0).

**Code and build**

- The sources moved to `wrapper/src/`. `wrapper/src/Makefile` defaults to the `stable` flavor  
  (before: `unknown`) and rebuilds objects when a header changes.
- The helpers in `tools/` return `std::string` and containers instead of filling buffers. Tool  
  dispatch uses the common `execProgram()` helper.
- The headers are self-contained; code used only by one file moved into it. Unused functions are  
  removed.
- `Target::setup()` is divided into sections, and the members of `Target` are grouped and renamed.
- One naming and formatting style, checked by `wrapper/check_coding_style.sh` (clang-tidy).
- A small JSON reader (`tools/json.h`) for `SDKSettings.json`.
- `wrapper/src/passthrough-compiler-options/generate.py` generates the option table from Clang's  
  `Options.td` using `llvm-tblgen` and from GCC's `*.opt` files. It records how many following  
  arguments each option consumes and excludes options already handled by the wrapper. The parser  
  supports combined value modes, multi-value options and appending the generated table.

## v3.0

OSXCross now has three build flavors. 3.0 merges the `testing` branch (newer cctools and ld64) and  
the `2.0-llvm-based` feature branch (LLVM tools and `ld64.lld`) into master; there was no 2.0  
release. This version covers all changes since v1.5.

### Added

- Build flavors, selected interactively or with `BUILD_FLAVOR=stable|latest|llvm` (default for  
  unattended builds: `stable`):
  - `stable`: cctools 986 and ld64 711
  - `latest`: cctools 1030.6.3 and ld64 956.6
  - `llvm`: LLVM tools and `ld64.lld`, with `as`, `ld` and `lipo` wrappers (optionally cctools  
    `lipo`); no i386 and x86_64h
- Support for the macOS 14, 15, 26 and 27 SDKs.
- `build.sh`: `ENABLE_ARCHS` restricts the target architectures.
- `build.sh` detects existing OSXCross installations and warns before reusing build and target  
  directories.
- Experimental ARM64 GCC support.
- `build_compiler_rt.sh`: support for Clang versions through 23 (Clang 23 uses LLVM main).
- CMake launchers (`<triple>-cmake`, `-cmake-gcc`, `-cmake-clang-gstdc++`, ...) and Objective-C  
  settings in the CMake toolchain.
- `xcrun --show-sdk-platform-version`.
- Setting `OSXCROSS_PRETEND_TO_BE_APPLE_CLANG` makes the Clang wrapper add  
  `-D__apple_build_version__=1`, so code guarded by this Apple Clang macro is enabled with upstream  
  Clang too. Any set value, including `0` or an empty value, enables it.
- `osxcross-macports`: packages for "any" architecture, better version matching, arm64 by default  
  from macOS 11.

### Changed

- Default versions: GCC 16.1.0 (`./build_gcc.sh`), Clang 22.1.8 (`./build_clang.sh`) and Apple Clang  
  21 (`./build_apple_clang.sh`).
- `tools/get_dependencies.sh` is refactored and covers all flavors.

### Fixed

- `build.sh` patches the libc++ `<exception>` header in the 10.7 and 10.8 SDKs to remove the  
  misplaced `_ATTRIBUTE(noreturn)` from the friend declaration of `rethrow_exception`, fixing C++  
  compilation errors.
- `build.sh` patches `usr/include/math.h` in macOS 27 SDKs to define missing `NAN` and `INFINITY`  
  macros when compiling C++ with Clang older than 22, fixing libc++ compilation errors.
- When targeting macOS 11 or later with GCC, the wrapper no longer replaces the selected deployment  
  target with 10.16. That compatibility workaround is now limited to Clang older than 11, which  
  cannot parse macOS 11 version numbers.
- `build_clang.sh` adds missing `<cstdint>` includes to LLVM 11 through 18 sources, fixing builds  
  with recent GCC versions whose standard headers no longer include it indirectly.
- Darwin versions of recent targets ([#427](https://github.com/tpoechtrager/osxcross/pull/427)).

### Removed

- `build_llvm_dsymutil.sh`.
- `build_binutils.sh`, which built binutils and GDB.

## v1.5

### Changed

- Updated cctools to 986 and ld64 to 711
- Updated TAPI library to 1300.6.5

## v1.4

### Changed

- Updated cctools to 973.0.1 and ld64 to 609

## v1.3

### Added

- Support for arm64 and arm64e targets

### Changed

- Updated TAPI library to 1100.0.11

## v1.2

### Added

- Support for ld64 `-lto_library <path>`

### Changed

- Updated cctools to 949.0.1 and ld64 to 512.4

### Removed

- Support for <= 10.5 SDKs. Use `osxcross-1.1` branch for these.

## v1.1

### Added

- Support for OpenBSD again

### Changed

- Updated cctools to 927.0.2 and ld64 to 450.3
- TARGET_DIR can now be configured via env (`TARGET_DIR=<path> ./build.sh`)
- Various other improvements and fixes

## v1.0

### Added

- Support for TAPIv3 stubs (including "zippering" target)
- Support for macOS SDKs up to 10.15
- SDK packaging script for ".xip" Xcode images
  - `tools/gen_sdk_package_pbzx.sh <xcode.xip>`
    - tested up to Xcode 10.2.1

### Changed

- cctools, ld64, apple-libtapi and xar are now "git clone"'d and no longer come with OSXCross.
- Updated cctools to 921 and ld64 to 409.12

### Fixed

- Implemented fix for [#171](https://github.com/tpoechtrager/osxcross/issues/171)
- Implemented fix for [#178](https://github.com/tpoechtrager/osxcross/issues/178)
- Implemented fix for [#182](https://github.com/tpoechtrager/osxcross/issues/182)

### Removed

- Support for Cygwin and \*BSD (besides FreeBSD)
- Support for building OSXCross with GCC

<details>
<summary>v0.1 – v0.15</summary>

## v0.15

### Added

- Support for ThinLTO:
  - https://clang.llvm.org/docs/ThinLTO.html
  - http://blog.llvm.org/2016/06/thinlto-scalable-and-incremental-lto.html
  - Requires LLVM/Clang >= 3.8. LLVM/Clang >= 3.9 is recommended.
- `USE_CLANG_AS` build.sh option:
  - Use Clang as assembler.

### Changed

- Updated cctools to 895
- Updated ld64 to 274.2 (without TAPIv2 support)

## v0.14

### Changed

- Updated cctools to 886
- Updated ld64 to 264.3.102

## v0.13

### Changed

- Updated cctools to 877.8
- Updated ld64 to 253.9

## v0.12

### Added

- Support for Xcode 7.x / El Capitan

### Changed

- Updated cctools to 877.5
- Updated ld64 to 253.3

## v0.11

### Added

- Support for `-stdc++` and `-gstdc++` compiler "shortcuts":
  - `o32-clang++`: uses libstdc++ for <= 10.8 and libc++ for >= 10.9
  - `o32-clang++-libc++`: uses the SDK's libc++
  - `o32-clang++-stdc++`: uses the SDK's libstdc++
  - `o32-clang++-gstdc++`: uses GCC's (build_GCC.sh) libstdc++
- Unit tests (wrapper)
- llvm-dsymutil build script
- dsymutil is now wrapped to llvm-dsymutil (LLVM >= 3.8 only)

### Changed

- `-oc-use-GCC-libs` has been renamed to `-foc-use-GCC-libstdc++`
- Support for generating fat object files with GCC and `-foc-use-GCC-libstdc++` has been removed.
- Support for setting the language standard via `OSXCROSS_C_STANDARD` / `OSXCROSS_CXX_STANDARD`  
  (env) has been removed

## v0.10

### Added

- Windows support via Cygwin
- OpenBSD and DragonFlyBSD support
- Linux ARM support
- Linux PPC/PPC64 support: Totally untested, but compiles
- GCC compiler support: OSXCross can now be built with GCC
- `osxcross-man` man page tool
- p7zip sdk packaging script
- A minimalistic xcrun tool
- Support for ccache symlinks
- darling-dmg sdk packaging script
- include path warnings for /usr/include and /usr/local/include (can be switched off via  
  `OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1`)
- An option to silence osxcross extension warnings (`OSXCROSS_NO_EXTENSION_WARNINGS=1`)

### Changed

- Improved and colorized wrapper error/warning/debug/info messages
- Updated cctools to 870
- Updated ld64 to 242

## v0.9

### Added

- binutils / gdb build script
- `OSXCROSS_GCC_NO_STATIC_RUNTIME` option (env)
- osxcross-macports: A minimalistic macports package manager

### Changed

- Updated cctools to 862
- Updated ld64 to 241.9

## v0.8

### Added

- Support for new `-arch x86_64h` (requires Clang 3.5+)
- Support for multiple `-arch` flags with GCC
- Scripts to make sdk extraction possible on linux (xcode 4.2 only)
- OS X 10.10 support (DP1)
- pkg-config wrapper

### Changed

- Updated cctools to 855
- Updated ld64 to 236.3
- GCC 4.9.0 -> GCC 4.9.2

## v0.7

### Added

- New compiler wrapper written in C++
- `-oc-use-GCC-libs` option (uses `./build_GCC.sh` libstdc++)
- 10.6 SDK support (10.4-10.9 are all supported now)
- `sw_vers` tool, which is required by some projects
- `-stdlib=` support for GCC (as an extension through the wrapper)
- `OSXCROSS_C_STANDARD` env var (set C standard globally)
- `OSXCROSS_CXX_STANDARD` env var (set C++ standard globally)
- macOS support (as host)

### Changed

- `osxcross-conf`, `osxcross-env` and the (fake) `dsymutil` are now implemented in the wrapper
- `<arch>-apple-darwinXX-cc/c++` defaults now to Clang
- Switched to two-space indents
- GCC 4.8.2 -> GCC 4.9.0

### Fixed

- `MACOSX_DEPLOYMENT_TARGET` env var is now handled correctly

## v0.6

### Added

- NetBSD support
- Dependencies installer script (Don Bright)
- SDK packaging script

## v0.5

### Added

- libc++ support (for both, Clang and GCC)
- FreeBSD support

### Changed

- Attempt to make the toolchain less path dependent
- Updated cctools to 845

### Fixed

- Help Clang to find its own intrinsic headers (this issue appears to be fixed in Clang 3.4+)
- Building the toolchain on 32 bit systems

## v0.4

### Added

- GCC build script
- A workaround for buggy unistd.h headers

## v0.3

### Added

- 10.9 SDK support
- `*-apple-darwin*-clang*` symlinks (same as invoking `oXX-clang`)

### Changed

- No need to build extra cctools binaries for targeting i386, symlinking the x86_64 builds works as  
  well

## v0.2

### Added

- A check for broken unistd.h
- Comments to build.sh

### Changed

- Updated cctools to 839 with ld64-134.9

### Fixed

- Check if macOS package is present in tarballs

## v0.1

Initial release.

</details>
