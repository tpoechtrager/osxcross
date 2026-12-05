# Building GCC

GCC is optional. The [main OSXCross build](osxcross.md) sets up a Clang toolchain for macOS.

## Contents

- [Prerequisites](#prerequisites)
- [Build the ARM64 Darwin GCC fork](#build-the-arm64-darwin-gcc-fork)
- [Build vanilla GCC](#build-vanilla-gcc-x86_64-with-i386-multilib-where-supported)
- [Enable Fortran](#enable-fortran)
- [Runtime and C++ library](#runtime-and-c-library)

## Prerequisites

[Build OSXCross](osxcross.md#build-and-install) first and add `target/bin` to `PATH`.

Install the build dependencies. On Debian or Ubuntu, this is:

```sh
sudo apt-get install gcc g++ zlib1g-dev libmpc-dev libmpfr-dev libgmp-dev
```

Alternatively, the script can download the sources of GMP, MPFR, MPC and ISL with GCC's  
`contrib/download_prerequisites` and build them together with GCC. It asks before it does.  
`DOWNLOAD_GCC_PREREQUISITES=1` downloads them without asking.  
`UNATTENDED=1` alone uses the libraries of the system.

## Build the ARM64 Darwin GCC fork

Use the Darwin fork maintained by [iains](https://github.com/iains) for arm64.

The script builds arm64 and x86_64 in separate build directories if they are enabled in OSXCross.  
The x86_64 compiler also builds i386 as a multilib, if i386 is enabled and supported.

The compiler programs are named `<arch>-apple-darwinXX-gcc`, for example `arm64-apple-darwinXX-gcc`.

```sh
# Build the default ARM64 Darwin GCC variant
./build_gcc_with_arm64_support.sh

# Choose another repository from iains (this example builds trunk)
ARM64_GCC_REPO=gcc-darwin-arm64 ./build_gcc_with_arm64_support.sh

# Without prompts, downloading GMP, MPFR, MPC and ISL
UNATTENDED=1 DOWNLOAD_GCC_PREREQUISITES=1 ./build_gcc_with_arm64_support.sh
```

## Build vanilla GCC (x86_64, with i386 multilib where supported)

Vanilla GCC targets x86_64. The build includes i386 multilib when i386 is enabled and supported  
by the SDK and build flavor. Set `GCC_VERSION` to select a release.

```sh
# Build the default GCC release
./build_gcc.sh

# Build a specific GCC release
GCC_VERSION=15.1.0 ./build_gcc.sh

# Without prompts, with the libraries of the system
UNATTENDED=1 ./build_gcc.sh
```

## Enable Fortran

Set `ENABLE_FORTRAN=1` with either GCC build script.

```sh
ENABLE_FORTRAN=1 ./build_gcc.sh
ENABLE_FORTRAN=1 ./build_gcc_with_arm64_support.sh
```

## Runtime and C++ library

Set `OSXCROSS_GCC_NO_STATIC_RUNTIME=1` to link the GCC runtime libraries dynamically.  
See [C++ library](../using/toolchain.md#c-library) for selecting libc++ or libstdc++.

When `clang++` uses the libstdc++ built by GCC, the wrapper adds `-femulated-tls` to match that  
library's TLS ABI. This needs Clang 3.8 or later. Use `-fno-emulated-tls` to override it. `clang`  
does not get it, because it would change the thread-local variables of C code. Add it for C++ files  
that `clang` compiles.
