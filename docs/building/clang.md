# Building LLVM/Clang and LLD

The scripts build LLVM, Clang and LLD for the host.  
LLD provides `ld64.lld`, the linker of the `llvm` flavor.  

You need this only if your system has no suitable Clang or `ld64.lld`.  
For example, SDK 27.x with the `llvm` flavor needs `ld64.lld` 23.1.3 or later.

## Choose a variant

| Variant | Script | Use |
| --- | --- | --- |
| Upstream LLVM/Clang | [`build_clang.sh`](#upstream-llvmclang) | Builds a tagged release of [llvm-project](https://github.com/llvm/llvm-project).<br>Use it unless you have a reason for Apple Clang. |
| Apple Clang | [`build_apple_clang.sh`](#apple-clang) | Builds a branch of Apple's fork ([swiftlang/llvm-project](https://github.com/swiftlang/llvm-project), [apple/llvm-project](https://github.com/apple/llvm-project) for older versions).<br>Use it only if you want to be closer to the Clang of Xcode. |

For OSXCross, upstream Clang has no disadvantage: the wrapper adds the target, the SDK and the  
deployment target itself. Both scripts take the same variables (see below) and install the same way.

## Dependencies

Debian/Ubuntu:

```sh
sudo apt install bash gcc g++ cmake curl unzip make patch sed gzip python3
```

## Upstream LLVM/Clang

```sh
ENABLE_CLANG_INSTALL=1 INSTALLPREFIX=/opt/clang ./build_clang.sh
export PATH=/opt/clang/bin:$PATH
```

Without `ENABLE_CLANG_INSTALL`, the script only builds. At the end it prints the build directory  
(`build/clang-<version>/build_stage2`), where `make install` installs into `INSTALLPREFIX`.

OSXCross uses the first `clang` in `PATH`, so put the new `bin` directory in front before you run  
[`./build.sh`](osxcross.md#build-and-install).

## Apple Clang

```sh
ENABLE_CLANG_INSTALL=1 INSTALLPREFIX=/opt/apple-clang ./build_apple_clang.sh
export PATH=/opt/apple-clang/bin:$PATH
```

Without `CLANG_VERSION`, the script builds the newest Apple Clang it knows. To build another one,  
give only the major version, such as `21`, or `next` for Apple's development branch:

```sh
CLANG_VERSION=21 ENABLE_CLANG_INSTALL=1 INSTALLPREFIX=/opt/apple-clang ./build_apple_clang.sh
```

The script downloads the Apple Clang source again on every run.

## Variables

| Variable | Default | Effect |
| --- | --- | --- |
| `CLANG_VERSION=<version>` | set in `build_clang.sh` | LLVM release to build. |
| `INSTALLPREFIX=<dir>` | `/usr/local` | Installation directory. |
| `ENABLE_CLANG_INSTALL=1` | not set | Install after the build. |
| `PORTABLE=1` | not set | Build without `-march=native`. |
| `ENABLE_FULL_BOOTSTRAP=1` | not set | Add a third build stage. |
| `ENABLE_COMPILER_WARNINGS=1` | not set | Show the warnings of the host compiler. |
| `UNATTENDED=1` | not set | No prompts. The build has two stages. |
| `JOBS=<num>` | number of CPUs | Parallel jobs. |

Without `PORTABLE`, the compiler is optimized for the CPU of the build machine and may not run on  
other machines. Set `PORTABLE=1` if you copy the result to another machine or into a container image.

The build has two stages: the host compiler builds a minimal Clang, which then builds the final one.  
This ensures the built compiler works and can build itself.
