# What is the wrapper and why do we need it?

## Contents

- [What the wrapper is](#what-the-wrapper-is)
- [Why we need it](#why-we-need-it)
- [What the wrapper implements](#what-the-wrapper-implements)
- [Environment variables](#environment-variables)
  - [Target and SDK](#target-and-sdk)
  - [Compiler](#compiler)
  - [Warnings and debugging](#warnings-and-debugging)
  - [Xcode tools](#xcode-tools)
  - [LLVM flavor](#llvm-flavor)
  - [pkg-config](#pkg-config)
  - [Tests](#tests)

## What the wrapper is

The OSXCross wrapper sets up Clang and GCC to build for macOS. Compiler commands such as  
`arm64-apple-darwinXX-clang` are links to the same wrapper executable. It reads the architecture  
and Darwin version from the command name, uses the command-line options and environment to  
determine the SDK, deployment target, C++ library and linker, and then runs the compiler with  
the resulting options.

The same executable also provides replacements for Apple tools such as `xcrun`, configures  
`pkg-config` to find MacPorts packages for the target, and provides `ld` and `as` shims  
for GCC in the LLVM build flavor.

## Why we need it

**Compatibility:** Some distributions patch Clang, unintentionally, in ways that change how it  
behaves. The wrapper passes everything explicitly, so OSXCross behaves the same everywhere.  
It also adjusts the options to the Clang you have, from current releases back to old ones such as  
Clang 10.

It is written in C++ and backed by extensive [unit and driver tests](../../wrapper/unit-tests/README.md).

**It turns the name into the target** (`arm64-apple-darwinXX-clang` compiles for arm64, ...):

- The wrapper reads the architecture and the Darwin version from the name it was called with.  
  `x86_64-apple-darwinXX-clang++-libc++` is Clang++ for x86_64 with libc++.
- A single installation can target multiple architectures through different compiler names.

**It keeps the settings consistent**

- The deployment target, the C++ library and the SDK depend on each other, so the wrapper chooses  
  them together. It stops with a message if the combination cannot work, for example libc++ with a  
  deployment target below 10.7.
- It accepts the options that build systems pass, such as response files, `-target` and  
  `-mtargetos=`, also with GCC.
- The workarounds for old Clang versions and SDKs live in the wrapper, not in every project.

**It bridges tools that do not fit**

- GCC generates options for Apple's ld64 and `as`. With the `llvm` flavor, the shims `ld` and `as`  
  translate them for `ld64.lld` and Clang.
- Scripts call `xcrun`, `xcodebuild` and `sw_vers`, which Linux and BSD do not have. The wrapper  
  provides stand-ins.
- OSXCross runs the host's `pkg-config` with its default package search paths disabled. It  
  accepts explicitly configured paths and can add the MacPorts package directories for the target.

## What the wrapper implements

**Wrapper for the compilers:**

- `clang` and `clang++`
- `clang++-libc++`, `clang++-stdc++` and `clang++-gstdc++`, which select the C++ library
- `cc` and `c++`, which always run Clang, also if GCC is installed
- `gcc`, `g++` and `g++-libc++` after [`./build_gcc.sh`](../building/gcc.md)

OSXCross installs these commands as `<arch>-apple-darwinXX-<name>`. It creates Clang, `cc` and `c++`  
links for each architecture enabled in the toolchain build, and GCC links for each architecture  
included in the GCC build.

**Xcode tools:**

- `xcrun`
- `xcodebuild`
- `sw_vers`

They stand in for Apple's tools, for scripts that call them. They also exist without prefix. On a  
macOS host they are not installed, because the host has its own. See  
[Xcode tools](toolchain.md#xcode-tools).

**OSXCross environment:**

- `osxcross-conf` prints the configuration.
- `osxcross-env` prints a `PATH` that includes the toolchain.
- `osxcross-man` starts `man` with the manual pages of the SDK and of [`build_gcc.sh`](../building/gcc.md).
- `osxcross` prints the version.
- `pkg-config` looks up packages for the target. See [pkg-config](pkg-config.md).

All of them except `pkg-config` also exist without prefix.

**LLVM flavor:**

- `ld` and `as` shims:
  - `ld` translates the options for `ld64.lld`.
  - `as` translates the options for Clang, which does the assembling. Apple's `as` does the same.
  - GCC needs both with this flavor. Its Darwin driver generates options for Apple's ld64 and  
    calls Darwin's `as`, and `ld64.lld` and Clang do not accept all of these options or expect a  
    different format.
- `lipo` runs the `lipo` of cctools, which [`./build.sh`](../building/osxcross.md#build-and-install) can build  
  as a replacement, and `llvm-lipo` otherwise. `OSXCROSS_FORCE_LLVM_LIPO=1` always selects `llvm-lipo`.
- `otool`, `nm`, `ar`, `libtool`, `install_name_tool`, `ranlib`, `strip`, `objdump` and others run  
  the LLVM tool of the same name under the Darwin name.

## Environment variables

### Target and SDK

| Variable | Effect | See |
|---|---|---|
| `MACOSX_DEPLOYMENT_TARGET=<version>` | Sets the deployment target. The compiler gets it as an option, not as an environment variable. The `ld` shim and `sw_vers` read it too. | [Deployment target](toolchain.md#deployment-target) |
| `SDKROOT=<dir>` | Selects the SDK. `xcrun`, the `as` and `ld` shims and `osxcross-conf` read it too. | [SDK selection](toolchain.md#sdk-selection) |
| `OSXCROSS_SDKROOT=<dir>` | Selects the SDK, after `SDKROOT`. | [SDK selection](toolchain.md#sdk-selection) |
| `OSXCROSS_CHECK_MIN_DEPLOYMENT_TARGET=1` | Rejects a deployment target below the minimum of the SDK. | |

### Compiler

| Variable | Effect | See |
|---|---|---|
| `OSXCROSS_MP_INC=1` | Adds the include, library and framework directories of the MacPorts packages. | [MacPorts packages](macports.md) |
| `OSXCROSS_GCC_NO_STATIC_RUNTIME=1` | GCC and `clang++-gstdc++` link the GCC runtime dynamically instead of statically. | |
| `OSXCROSS_PRETEND_TO_BE_APPLE_CLANG=1` | Defines `__apple_build_version__=1` for Clang. | |
| `OSXCROSS_FIND_INTRINSICS_VIA_PRINT_RESOURCE_DIR=1` | Finds the intrinsic headers of Clang by asking `clang -print-resource-dir`, without checking the usual directories first. The wrapper falls back to this anyway when they have no headers, as on NixOS. The variable makes it explicit. | |
| `TMPDIR=<dir>` | Where the wrapper writes the temporary response file for the compiler. | |

### Warnings and debugging

| Variable | Effect | See |
|---|---|---|
| `OCDEBUG=<level>` | `1` prints what the wrapper parses and builds, `2` adds the SDK, target and compiler. | [Debugging](debugging.md) |
| `OSXCROSS_NO_EXTENSION_WARNINGS=1` | Turns off the warnings for extensions of OSXCross. | [C++ library](toolchain.md#c-library) |
| `OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1` | Turns off the warning for include options with a path of the host. | [Compiling and building](toolchain.md#compiling-and-building) |
| `OSXCROSS_NO_10_5_DEPRECATION_WARNING=1` | Turns off the warning for deployment targets below 10.6. | [Deployment target](toolchain.md#deployment-target) |
| `OSXCROSS_XCRUN_NO_ENV_WARNING=1` | Turns off the warning for the variables that `xcrun` ignores. | [Xcode tools](toolchain.md#xcode-tools) |

### Xcode tools

| Variable | Effect | See |
|---|---|---|
| `xcrun_log=1` | `xcrun` prints the command before it runs it, like `-l`. | [Xcode tools](toolchain.md#xcode-tools) |
| `DEVELOPER_DIR`, `TOOLCHAINS`, `xcrun_verbose` | `xcrun` ignores them with a warning. | [Xcode tools](toolchain.md#xcode-tools) |
| `OSXCROSS_SW_VERS_OSX_VERSION=<version>` | The product version that `sw_vers` prints. | [Xcode tools](toolchain.md#xcode-tools) |

### LLVM flavor

| Variable | Effect | See |
|---|---|---|
| `OSXCROSS_FORCE_LLVM_LIPO=1` | The `lipo` shim always runs `llvm-lipo`. | [What the wrapper implements](#what-the-wrapper-implements) |
| `OSXCROSS_AS_TARGET_VERSION=<version>` | The deployment target for the `as` shim. The wrapper sets it for GCC. | |

### pkg-config

| Variable | Effect | See |
|---|---|---|
| `OSXCROSS_PKG_CONFIG_NO_MP_INC=1` | `pkg-config` does not use the MacPorts packages. | [pkg-config](pkg-config.md) |
| `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1` | `pkg-config` uses the `PKG_CONFIG_*` variables as they are. | [pkg-config](pkg-config.md) |
| `OSXCROSS_PKG_CONFIG_*` | `pkg-config` maps them to `PKG_CONFIG_*`. | [pkg-config](pkg-config.md) |

### Tests

| Variable | Effect |
|---|---|
| `OSXCROSS_UNIT_TEST=2` | The wrapper writes the command it would run into the file named by `OSXCROSS_UNIT_TEST_OUTPUT` and does not run it. |
| `OSXCROSS_UNIT_TEST_OUTPUT=<file>` | The file for the command. |
| `OSXCROSS_PROG_NAME=<name>` | Replaces the program name. |
