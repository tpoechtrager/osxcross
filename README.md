# macOS Cross-Toolchain for Linux and \*BSD

See [CHANGELOG.md](CHANGELOG.md) for changes in each version.

## What is OSXCross

**OSXCross** provides a macOS cross-compilation toolchain.

## Build flavors

OSXCross provides three build flavors:

`stable` (default):

* Uses `cctools 986` and `ld64 711`.
* Known to be stable and well-working.

`latest`:

* Uses `cctools 1035.1.102` and `ld64 957.1`.
* Takes the longest to build because the newer tool versions require additional dependencies.

`llvm`:

* Uses LLVM tools and `ld64.lld` instead of cctools and `ld64`.
* Is the easiest flavor to build and is recommended for new projects.
* Supports `arm64`, `arm64e`, and `x86_64` targets. It does not support `i386` or `x86_64h`.
* Can optionally use `cctools lipo` instead of `llvm-lipo` for improved compatibility.

## Supported OSes and architectures

- **Host OSes**: Linux, *BSD
- **Host architectures**: x86, x86\_64, ARM, AArch64/arm64
- **Target architectures**: arm64, arm64e, x86\_64, x86\_64h, i386

## How it works

OSXCross combines a host compiler, a packaged macOS SDK, Darwin-compatible  
binary utilities, and a compiler wrapper into a cross-compilation toolchain.

The selected build flavor determines which binary utilities and linker are used:

- The `stable` and `latest` flavors build
  [cctools-port](https://github.com/tpoechtrager/cctools-port), including tools  
  such as `ar`, `lipo`, and `otool`, together with the `ld64` linker.
- The `llvm` flavor uses the corresponding LLVM tools and `ld64.lld`.  
  It can optionally build `cctools lipo` as a compatibility replacement for `llvm-lipo`.

[`./build.sh`](docs/building/osxcross.md#build-and-install) installs the macOS SDK,
prepares the tools and dependencies for the  
selected build flavor, and compiles the OSXCross wrapper.

When you run a target-prefixed compiler command (such as `arm64-apple-darwinXX-clang`),  
the wrapper sets the target triple, SDK sysroot, deployment target and linker for macOS.


Additional scripts can build optional compiler and runtime components:

- [`./build_clang.sh`](docs/building/clang.md#upstream-llvmclang) builds upstream LLVM/Clang and LLD.
- [`./build_apple_clang.sh`](docs/building/clang.md#apple-clang) builds Apple Clang.
- [`./build_gcc.sh`](docs/building/gcc.md#build-vanilla-gcc-x86_64-with-i386-multilib-where-supported) builds vanilla GCC for x86_64, with i386 multilib where supported.
- [`./build_gcc_with_arm64_support.sh`](docs/building/gcc.md#build-the-arm64-darwin-gcc-fork) builds an experimental Darwin GCC fork for ARM64 and x86_64.
- [`./build_compiler_rt.sh`](docs/building/compiler-rt.md) builds the compiler-rt runtime library.

## SDK

OSXCross supports two types of SDKs:

- [Apple's proprietary SDK](docs/building/sdk.md#packaging-apples-sdk) (**recommended**): extracted from Xcode or the Xcode Command Line Tools.
- The [OSXCross Open SDK](docs/building/sdk.md#osxcross-open-sdk): built from open source only. It is not a full replacement for Apple's SDKs.

**See [docs/building/sdk.md](docs/building/sdk.md) for instructions on getting an SDK.**

## Getting started

- [Read the full build instructions](docs/building/osxcross.md).

### Quick start

1. Install the [build dependencies](docs/building/dependencies.md).
2. Prepare a [macOS SDK](docs/building/sdk.md) and put the archive in `tarballs/`.
3. Run `./build.sh` from the repository root and press Enter to select the default `stable` flavor.
4. Add the tools to `PATH` (`export PATH="$PWD/target/bin:$PATH"`).

### Hello world

Run `osxcross-conf` and replace `darwinXX` in the command below  
with the `OSXCROSS_TARGET` value from its output.

```sh
printf '%s\n' 'int main(void) { return 0; }' | x86_64-apple-darwinXX-clang -x c - -o hello
file hello
```

## Documentation

### Building

| Guide | Covers |
| --- | --- |
| [docs/building/osxcross.md](docs/building/osxcross.md) | Build flavors, SDK selection and installation options. |
| [docs/building/dependencies.md](docs/building/dependencies.md) | Required packages and how to install them. |
| [docs/building/sdk.md](docs/building/sdk.md) | Packaging an Apple SDK or using the [OSXCross Open SDK](https://github.com/tpoechtrager/osxcross-open-sdk/). |
| [docs/building/gcc.md](docs/building/gcc.md) | Building vanilla GCC or the ARM64 Darwin fork. |
| [docs/building/compiler-rt.md](docs/building/compiler-rt.md) | Clang runtimes and sanitizers on macOS. |
| [docs/building/clang.md](docs/building/clang.md) | Building upstream LLVM or Apple Clang for the host. |

### Using OSXCross

| Guide | Covers |
| --- | --- |
| [docs/using/toolchain.md](docs/using/toolchain.md) | <ul><li>Clang and GCC with Make, Autotools and CMake</li><li>C++ libraries, LTO and universal binaries</li><li>Deployment targets and SDK selection</li><li>Xcode tools (<code>xcrun</code>, <code>xcodebuild</code>, <code>sw_vers</code>) and MacPorts</li></ul> |
| [docs/using/wrapper.md](docs/using/wrapper.md) | How OSXCross configures compiler calls and which tools it provides. |
| [docs/using/cmake.md](docs/using/cmake.md) | Launchers, compiler selection and dependency discovery. |
| [docs/using/macports.md](docs/using/macports.md) | Installing macOS packages for cross-compilation. |
| [docs/using/pkg-config.md](docs/using/pkg-config.md) | Finding target packages and configuring search paths. |
| [docs/using/debugging.md](docs/using/debugging.md) | Inspecting wrapper commands and generating debug symbols. |

See [docs/known-bugs.md](docs/known-bugs.md) for known problems and workarounds.

## Legacy branches

- [`osxcross-1.1`](https://github.com/tpoechtrager/osxcross/tree/osxcross-1.1) supports the Mac OS X 10.4u and 10.5 SDKs.
- [`ppc-test`](https://github.com/tpoechtrager/osxcross/tree/ppc-test) supports PowerPC targets.

## License

- `scripts/wrapper`: GPLv2
- `cctools/ld64`: APSL 2.0 (legacy)
- `xar`: New BSD
