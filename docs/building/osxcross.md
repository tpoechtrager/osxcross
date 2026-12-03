# Building OSXCross

## Contents

- [Prerequisites](#prerequisites)
- [Build flavors](#build-flavors)
- [Build and install](#build-and-install)
  - [Build examples](#build-examples)
- [All build options](#all-build-options)
- [Check the installation](#check-the-installation)
- [Optional compilers and runtimes](#optional-compilers-and-runtimes)

## Prerequisites

1. Install the [build dependencies](dependencies.md) for the flavor you plan to use.
2. Obtain a [macOS SDK](sdk.md) and put the archive in `tarballs/` in the repository root.

If your system lacks a suitable Clang or LLD, see [Building LLVM/Clang and LLD](clang.md).

## Build flavors

| Flavor | Tools and linker | Notes |
| --- | --- | --- |
| `stable` | cctools 986 and ld64 711 | Default. |
| `latest` | cctools 1035.1.102 and ld64 957.1 | Takes longer to build and requires additional dependencies. |
| `llvm` | LLVM tools and `ld64.lld` | Easiest to build, recommended for new projects.<br><br>Supports arm64, arm64e and x86_64.<br>i386 and x86_64h are not supported. |

## Build and install

From the repository root, run `./build.sh`. Select a build flavor and review the configuration  
printed by the script. Press Enter at the flavor prompt to select `stable`.

```sh
./build.sh
```

**After the build, add the installation's `bin/` directory to `PATH`.**

```sh
export PATH="$PWD/target/bin:$PATH"
osxcross-conf
```

### Build examples

By default, the script installs into `target/` and detects a single SDK archive in `tarballs/`.  
If you have several SDK archives, set `SDK_VERSION` to the version in the filename.  
Choose the command below that fits your build.

```sh
# Use LLVM tools and ld64.lld
BUILD_FLAVOR=llvm ./build.sh

# Build the latest flavor without prompts
UNATTENDED=1 BUILD_FLAVOR=latest ./build.sh

# Install outside the repository
TARGET_DIR="$HOME/.local/osxcross" ./build.sh

# Select MacOSX26.5.sdk.tar.xz
SDK_VERSION=26.5 ./build.sh

# Set the default deployment target to macOS 11.0
DEFAULT_DEPLOYMENT_TARGET=11.0 ./build.sh

# Set the SDK, architectures, deployment target and installation directory
SDK_VERSION=26.5 ENABLE_ARCHS="arm64 x86_64" DEFAULT_DEPLOYMENT_TARGET=11.0 \
  TARGET_DIR="$PWD/target-26.5" ./build.sh
```

## All build options

| Variable | Effect |
| --- | --- |
| `BUILD_FLAVOR=<flavor>` | Selects `stable`, `latest` or `llvm`. |
| `UNATTENDED=1` | Runs without prompts and selects `stable` if `BUILD_FLAVOR` is unset. |
| `SDK_VERSION=<version>` | Selects an SDK archive from `tarballs/`. |
| `TARGET_DIR=<dir>` | Sets the toolchain installation directory. |
| `ENABLE_ARCHS="<arch> ..."` | Builds only the listed architectures. The SDK and build flavor must support each one. |
| `DEFAULT_DEPLOYMENT_TARGET=<version>` | Sets the toolchain's default minimum macOS version. Choose a version no newer than the SDK. |
| `JOBS=<num>` | Sets the number of parallel build jobs. |
| `OCDEBUG=1` | Prints shell commands as they run. |

## Check the installation

Replace `darwinXX` with the value of `OSXCROSS_TARGET` from `osxcross-conf`. For an installation  
with x86_64 enabled, compile a small program and check that `file` reports an x86_64 Mach-O.

```sh
printf '%s\n' 'int main(void) { return 0; }' | x86_64-apple-darwinXX-clang -x c - -o hello
file hello
```

See [Using the toolchain](../using/toolchain.md) for compiler options and build-system examples.

## Optional compilers and runtimes

- [Build GCC](gcc.md) to add GCC and its C++ library to the toolchain.
- [Build compiler-rt](compiler-rt.md) to install Clang's macOS runtimes, including sanitizers.
