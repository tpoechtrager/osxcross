# MacPorts packages

`osxcross-macports` is a small package manager for the binary packages of MacPorts. It downloads  
libraries such as libpng or freetype with their dependencies, so you do not have to build them for  
macOS yourself. The packages are installed into `<target>/macports/pkgs`.

`osxcross-mp` and `omp` are short names for `osxcross-macports`.

## Requirements and setup

It needs:

- `bash`
- `curl` or `wget`
- the commands `openssl`, `bzip2`, `tar` and `rev`
- `gsort` (GNU `sort`) on BSD

Set `MACOSX_DEPLOYMENT_TARGET` before every call. The script exits without it. The value selects  
the MacPorts platform and the architecture of the packages:

- 10.6 to 10.16: x86_64 packages
- 11 to 15, 26 and 27: arm64 packages

MacPorts has no packages for 10.5 and older. Any other value ends with "unsupported deployment  
target".

## Commands

- `install <pkg>...` installs the packages and their dependencies.
- `search <text>` prints the names of matching packages.
- `upgrade` reinstalls the latest version of every installed package.
- `update-cache` updates the search index.
- `clear-cache` removes the downloads and the search index.
- `remove-dylibs` removes all `.dylib` files, which is useful for static linking.
- `fake-install <pkg>...` marks packages as installed without installing them. Use it for  
  dependencies that do not exist as packages.

There is no uninstall command. Remove `<target>/macports` and install the other packages again.

Installed packages are recorded by name. A package that is installed for one architecture is  
skipped for another, so remove `<target>/macports` before you switch the architecture.

Only one call runs at a time. If a call was killed, remove `/tmp/osxcross-macports-lock` by hand.

## Options

- `-v`, `--verbose` prints more messages. `-v=2` also traces the script.
- `-s`, `--static` removes the `.dylib` files of the packages it installs, so that programs link  
  the static libraries. The dylibs have `/opt/local/lib` as their install name, which a Mac  
  without MacPorts does not have.
- `-c <lib>`, `--cflags <lib>` and `-l <lib>`, `--ldflags <lib>` print the flags of a library, as  
  `pkg-config` does.
- `-x86_64`, `-arm64`, `-32` (i386) and `-universal` select another architecture than the one of  
  the deployment target.
- `-sm`, `--select-mirror` selects a mirror.
- `-h`, `--help` prints a note about this page.

## Downloads

The first call asks for a mirror. With `UNATTENDED=1` it takes the first one. If a mirror fails,  
the script tries the others. `OSXCROSS_MACPORTS_MIRROR=<url>` uses only that mirror.

The script checks the MacPorts public key and the signature of every package. It stops with an  
error if one does not verify.

## Using the packages

- `x86_64-apple-darwinXX-pkg-config` and `arm64-apple-darwinXX-pkg-config` find the installed  
  packages. `OSXCROSS_PKG_CONFIG_NO_MP_INC=1` turns this off. See [pkg-config.md](pkg-config.md).
- With `OSXCROSS_MP_INC=1`, the compiler wrapper adds the include, library and framework  
  directories of the packages: `-isystem`, `-L` and `-iframework` for  
  `<macports>/pkgs/opt/local/{include,lib,Library/Frameworks}`.  
  Your own `-I`, `-L` and `-F` options take precedence.
- CMake finds the packages as well. See [cmake.md](cmake.md).

```sh
MACOSX_DEPLOYMENT_TARGET=11.0 osxcross-macports install libpng
MACOSX_DEPLOYMENT_TARGET=11.0 osxcross-macports --cflags libpng
arm64-apple-darwinXX-pkg-config --cflags --libs libpng
OSXCROSS_MP_INC=1 arm64-apple-darwinXX-clang test.c -lpng -o test
OSXCROSS_MP_INC=1 make
```
