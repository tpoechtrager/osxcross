# Using the toolchain

The compiler programs are links to the wrapper. See [the wrapper](wrapper.md) for what it does.

## Contents

- [Compiling and building](#compiling-and-building)
- [C++ library](#c-library)
- [LTO](#lto)
- [Universal binaries](#universal-binaries)
- [Deployment target](#deployment-target)
- [SDK selection](#sdk-selection)
- [Xcode tools](#xcode-tools)
- [MacPorts](#macports)

## Compiling and building

Replace `darwinXX` with the Darwin version of your build, for example `darwin25.5`.  
`osxcross-conf` prints it as `OSXCROSS_TARGET`.

- **Compile source files**

  ```sh
  arm64-apple-darwinXX-clang++ test.cpp -O3 -o test
  x86_64-apple-darwinXX-clang++ test.cpp -O3 -o test
  ```

  Depending on your build, compiler commands are available for `x86_64`, `x86_64h`, `arm64`,  
  `arm64e` and `i386`. If you built GCC for the architecture you want, use the corresponding  
  `g++` command.

  `xcrun` works as well. Without `-arch`, it builds for the default architecture of your build.  
  `osxcross-conf` prints it as `OSXCROSS_DEFAULT_ARCH`.

  ```sh
  xcrun clang++ test.cpp -O3 -o test
  ```

  `-arch` selects the architecture:

  ```sh
  xcrun clang++ -arch x86_64 test.cpp -O3 -o test
  ```

- **Makefile and autotools projects**

  ```sh
  make CC=arm64-apple-darwinXX-clang CXX=arm64-apple-darwinXX-clang++
  CC=arm64-apple-darwinXX-clang CXX=arm64-apple-darwinXX-clang++ ./configure --host=arm64-apple-darwinXX
  ```

  `--host` alone is not enough for C: without a `-gcc` for the target, autoconf takes the `gcc` of  
  the host. Set `CC`.

- **CMake**

  ```sh
  arm64-apple-darwinXX-cmake -S . -B build
  cmake --build build
  ```

  See [cmake.md](cmake.md) for choosing GCC or another C++ library, universal binaries and  
  package discovery.

The wrapper warns about `-I`, `-isystem` and similar options with a path of the host, such as  
`/usr/include`, because the compiler would pick up headers of the build host.  
`OSXCROSS_NO_INCLUDE_PATH_WARNINGS=1` turns the warning off.

## C++ library

OSXCross works with three C++ libraries:

**Included in the SDK:**

- **libc++** is the version Apple ships with the SDK. It is available from SDK 10.7 on and is  
  the only C++ library in SDK 10.14 and later.
- **libstdc++** is the one of GCC 4.2.1, which only supports C++98/03. It is available in SDKs up  
  to 10.13.

**Built by [`build_gcc.sh`](../building/gcc.md):**

- **libstdc++** has the version of the GCC you build, so it supports newer standards.  
  Clang can use it as well. See below.

**Clang** without `-stdlib=` uses libc++ if the deployment target is 10.9 or later, or if the SDK is  
10.14 or later. Otherwise it uses the libstdc++ of the SDK. `clang` compiles C++ files with the same  
library as `clang++`, but like Apple's `clang` it links no C++ library.

**GCC** uses its builtin libstdc++ by default. As an extension of OSXCross, you can make it use  
libc++ with `-stdlib=libc++` or `g++-libc++`.

Selecting the C++ library:

- **Clang:**
  - libc++: `-stdlib=libc++` or `arm64-apple-darwinXX-clang++-libc++`
  - libstdc++ of the SDK: `-stdlib=libstdc++` or `arm64-apple-darwinXX-clang++-stdc++`
  - libstdc++ of [`build_gcc.sh`](../building/gcc.md): `-stdlib=gcc-libstdc++` (extension) or  
    `arm64-apple-darwinXX-clang++-gstdc++`
- **GCC:**
  - libc++: `-stdlib=libc++` (extension) or `x86_64-apple-darwinXX-g++-libc++`

OSXCross prints a warning for each extension. `OSXCROSS_NO_EXTENSION_WARNINGS=1` turns the warnings  
off.

In a universal binary built with Clang 16 or later, each architecture can have its own C++ library,  
see [Universal binaries](#universal-binaries).

## LTO

Requirements:

- **Clang:**
  - `stable` and `latest` flavors: `llvm-dev` must be installed when you run  
    [`./build.sh`](../building/osxcross.md#build-and-install). ld64 loads its `libLTO.so` at run time.
  - `llvm` flavor: No extra requirement. `ld64.lld` does the LTO.
- **GCC:** No extra requirement. [`build_gcc.sh`](../building/gcc.md) enables GCC's own LTO support.

Usage examples:

- **Clang**

  ```sh
  arm64-apple-darwinXX-clang++ test1.cpp -O3 -flto -c
  arm64-apple-darwinXX-clang++ test2.cpp -O3 -flto -c
  arm64-apple-darwinXX-clang++ -O3 -flto test1.o test2.o -o test
  ```

  ThinLTO in one command:

  ```sh
  arm64-apple-darwinXX-clang++ -O3 -flto=thin test1.cpp test2.cpp -o test
  ```

- **GCC**

  ```sh
  x86_64-apple-darwinXX-g++ -O3 -flto test1.cpp test2.cpp -o test
  ```

## Universal binaries

A universal binary (also called fat binary) contains the code for several architectures in one  
file, for example arm64 and x86_64. The same file then runs natively on Apple silicon and on Intel  
Macs, so you ship one binary instead of one per architecture.

- **Clang** builds them in one step:

  ```sh
  arm64-apple-darwinXX-clang++ -arch arm64 -arch x86_64 test.cpp -O3 -o test
  arm64-apple-darwinXX-lipo -info test
  ```

- **GCC** builds one architecture at a time. With GCC installed for both architectures, build  
  each binary separately and combine them with `lipo`.

  ```sh
  x86_64-apple-darwinXX-g++ test.cpp -O3 -o test.x86_64
  arm64-apple-darwinXX-g++ test.cpp -O3 -o test.arm64
  arm64-apple-darwinXX-lipo -create test.x86_64 test.arm64 -output test
  ```

With Clang, each architecture gets its own [deployment target](#deployment-target). It is the  
deployment target you set or the default, but at least the first macOS version that runs the  
architecture, such as 11.0 for arm64. With a default of 10.13, `-arch x86_64 -arch arm64` builds  
x86_64 for macOS 10.13 and arm64 for macOS 11.0.

`-Xarch_<arch>` before `-mmacos-version-min=<version>` or `-mtargetos=macos<version>` sets the  
deployment target of one architecture. This builds x86_64 for macOS 10.13 and arm64 for  
macOS 13.0:

```sh
arm64-apple-darwinXX-clang++ -arch x86_64 -arch arm64 -mmacos-version-min=10.13 \
  -Xarch_arm64 -mmacos-version-min=13.0 test.cpp -o test
```

As with Clang, the last of these options that applies to an architecture wins, with or without  
`-Xarch_`. `-mtargetos=` and `-mmacos-version-min=` are only an error together if both apply to  
the same architecture.

arm64 and arm64e get the same deployment target, the higher of the two, and so do x86_64 and  
x86_64h. If only one of x86_64 and x86_64h is built, both `-Xarch_x86_64` and `-Xarch_x86_64h`  
apply to it, as with Clang 23. `-Xarch_arm64` does not apply to arm64e alone.

With Clang 16 and later, `-Xarch_<arch> -stdlib=<library>` sets the [C++ library](#c-library) of  
one architecture, for example `-Xarch_x86_64 -stdlib=gcc-libstdc++ -Xarch_arm64 -stdlib=libc++`.  
arm64 and arm64e get the same library, and so do x86_64 and x86_64h. With older Clang versions,  
different libraries for the architectures are an error.

With GCC, which builds only one architecture, `-Xarch_<arch>` before `-mmacos-version-min=`,  
`-mtargetos=` or `-stdlib=` (extension with GCC) applies if `<arch>` is the architecture of the  
call and is unused otherwise.

For CMake, see [Universal Binaries](cmake.md#universal-binaries).

## Deployment target

The deployment target is the oldest macOS version the program runs on. You can set it with:

- `-mmacos-version-min=<version>` (older name: `-mmacosx-version-min=`)
- `-mtargetos=macos<version>` (extension with GCC)
- `-target <triple>` or `--target=<triple>` (extension with GCC). The triple carries the  
  version as a macOS version (`arm64-apple-macos11.0`) or as a Darwin version  
  (`arm64-apple-darwin24`, which is macOS 15).
- `MACOSX_DEPLOYMENT_TARGET=<version>` (environment variable)

If you combine them, the first one in this list wins:

1. `-mtargetos=`
2. `-target` or `--target=` with a macOS version
3. `-mmacos-version-min=`
4. `MACOSX_DEPLOYMENT_TARGET`
5. `-target` or `--target=` with a Darwin version

`-mtargetos=` cannot be combined with `-mmacos-version-min=` or a macOS triple. That is an error.

Without any of them, the default of your build applies. It is set in  
[`build.sh`](../building/osxcross.md#build-and-install), and `osxcross-conf` prints it as  
`OSXCROSS_DEFAULT_DEPLOYMENT_TARGET`. For arm64 and arm64e, the default is at least 11.0.

A deployment target below 10.6 is not supported and prints a warning.  
`OSXCROSS_NO_10_5_DEPRECATION_WARNING=1` turns the warning off.

```sh
arm64-apple-darwinXX-clang++ -mmacos-version-min=11.0 test.cpp -o test
arm64-apple-darwinXX-clang++ -mtargetos=macos11.0 test.cpp -o test
arm64-apple-darwinXX-clang++ --target=arm64-apple-macos11.0 test.cpp -o test
MACOSX_DEPLOYMENT_TARGET=11.0 make
```

For the deployment target of each architecture of a universal binary, see  
[Universal binaries](#universal-binaries).

## SDK selection

To compile against a different SDK than the installed one, use one of these:

- `-isysroot <dir>`
- `--sysroot=<dir>`
- `SDKROOT=<dir>` (environment variable, an absolute path; extension with GCC)
- `OSXCROSS_SDKROOT=<dir>` (environment variable)

If you combine them, the first one in this list wins:

1. `-isysroot`
2. `--sysroot=`
3. `SDKROOT`
4. `OSXCROSS_SDKROOT`

`xcrun -sdk <name>` also accepts the name of an installed SDK, such as `macosx14.5`.

```sh
arm64-apple-darwinXX-clang++ -isysroot /opt/sdks/MacOSX14.5.sdk test.cpp -o test
SDKROOT=/opt/sdks/MacOSX14.5.sdk make
xcrun -sdk macosx14.5 clang++ test.cpp -o test
```

GCC may fail with another SDK. [`./build_gcc.sh`](../building/gcc.md) installs fixed copies of a few  
headers of the SDK it was built with, and GCC prefers them over the headers of the selected SDK.

## Xcode tools

OSXCross provides stand-ins for `xcrun`, `xcodebuild` and `sw_vers`, so that build scripts and tools  
that call them also work on a Linux or BSD host.

Other Xcode tools such as `codesign`, `xcode-select`, `plutil` and `swiftc` are not provided.

### xcrun

`xcrun <tool>` runs a tool of the installation: `xcrun clang` runs `arm64-apple-darwinXX-clang` in  
a build whose default architecture is arm64. A tool that is not part of OSXCross is searched in  
`PATH`, so `xcrun git status` works. The tool gets the selected SDK as `SDKROOT`.

- `-sdk <sdk>` selects the SDK by directory or by name such as `macosx14.5`. `macosx` is the default  
  SDK.
- `-f` or `--find` prints the path of a tool without running it.
- `--show-sdk-path`, `--show-sdk-version`, `--show-sdk-platform-path` and  
  `--show-sdk-platform-version` print the SDK and its platform.
- `-l` or `--log` prints the command before it runs.
- `-v`, `-k`, `-n`, `--no-cache`, `--kill-cache` and `--toolchain` are accepted and ignored.  
  `DEVELOPER_DIR` and `TOOLCHAINS` are ignored with a warning, which  
  `OSXCROSS_XCRUN_NO_ENV_WARNING=1` turns off.

A prefixed program such as `x86_64-apple-darwinXX-xcrun` finds the tools of the architecture in its  
prefix. Usage errors exit with status 64, as with Apple's `xcrun`.

```sh
xcrun clang++ -arch x86_64 test.cpp -o test
xcrun -f clang
make CC="$(xcrun -f clang)" CXX="$(xcrun -f clang++)"
xcrun --show-sdk-path
xcrun --show-sdk-version
xcrun -sdk macosx14.5 --show-sdk-path
xcrun -l clang -c test.c -o test.o
```

### xcodebuild

`xcodebuild` is a stub for scripts. It reports versions and SDK information.  
It cannot build Xcode projects.

- `-version` prints a fixed Xcode version and build version.
- `-version -sdk <sdk>` prints the keys `SDKVersion`, `Path`, `PlatformVersion` and `PlatformPath`,  
  followed by the text keys of the SDK's `SystemVersion.plist` such as `ProductName`,  
  `ProductVersion` and `ProductBuildVersion`. With key names after the SDK, such as  
  `SDKVersion Path`, it prints only the values of these keys, one per line.
- `-license check` succeeds. `-license accept` and the other license actions are not supported  
  and exit with status 64.

```sh
xcodebuild -version
xcodebuild -version -sdk macosx
xcodebuild -version -sdk macosx SDKVersion Path
xcodebuild -license check
```

### sw_vers

`sw_vers` prints the product name, version and build of macOS as scripts expect it. The product  
version is the deployment target: `MACOSX_DEPLOYMENT_TARGET`, otherwise the default of your build.  
The name is `macOS` from 11.0 and `Mac OS X` below. The build version is always `0CFFFF`.  
`-productName`, `-productVersion` and `-buildVersion` print one value.

```sh
sw_vers
sw_vers -productVersion
MACOSX_DEPLOYMENT_TARGET=14.0 sw_vers
```

## MacPorts

`osxcross-macports` installs binary MacPorts packages for the target.  
See [macports.md](macports.md).
