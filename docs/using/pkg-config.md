# pkg-config

Use `arm64-apple-darwinXX-pkg-config` or `x86_64-apple-darwinXX-pkg-config` to get compiler and  
linker flags for macOS packages. Both commands run the host's `pkg-config`, which must be on `PATH`.

The [wrapper](wrapper.md) disables the default search directories, such as `/usr/lib/pkgconfig`.  
By default, it passes `OSXCROSS_PKG_CONFIG_*` settings as `PKG_CONFIG_*` and adds the  
[MacPorts package directories](macports.md) when available.

To override the build system's choice of `pkg-config`, set `PKG_CONFIG` explicitly.

```sh
export PKG_CONFIG=arm64-apple-darwinXX-pkg-config
```

## No-op

By default, if you have neither MacPorts packages nor configured target settings, the wrapper  
prints this warning and exits with status 1 before calling `pkg-config`.

```
osxcross: warning: arm64-apple-darwinXX-pkg-config is a no-op - please see docs/using/pkg-config.md for more
```

## MacPorts packages

The wrapper searches the MacPorts `lib/pkgconfig` and `share/pkgconfig` directories after the  
directories in `OSXCROSS_PKG_CONFIG_PATH`. It sets the sysroot to `<target>/macports/pkgs` so the  
flags point to the installed MacPorts headers and libraries.

Set `OSXCROSS_PKG_CONFIG_NO_MP_INC=1` to ignore MacPorts packages.

## Packages outside MacPorts

Set `OSXCROSS_PKG_CONFIG_PATH` to the directory containing your `.pc` files, for example  
`$HOME/mylibs/lib/pkgconfig`. If your libraries need their own sysroot, set  
`OSXCROSS_PKG_CONFIG_SYSROOT_DIR`. The wrapper then skips the MacPorts directories.

## Pitfalls

- **Finding the right `.pc` file can still give you the wrong flags.** A custom search path leaves  
  MacPorts enabled. Its sysroot also applies to your own `-I` and `-L` flags. For example,  
  `-L/opt/foo/lib` can become `-L<target>/macports/pkgs/opt/foo/lib`.
- **Each `pkg-config` call uses one sysroot.** If your libraries and MacPorts need different  
  sysroots, query them in separate calls.

## Variables

| Variable | Effect |
|---|---|
| `OSXCROSS_PKG_CONFIG_PATH=<dirs>` | Passed on as `PKG_CONFIG_PATH`. Directories with `.pc` files, searched before the MacPorts ones. |
| `OSXCROSS_PKG_CONFIG_LIBDIR=<dirs>` | Passed on as `PKG_CONFIG_LIBDIR`. Replaces the empty default search path. |
| `OSXCROSS_PKG_CONFIG_SYSROOT_DIR=<dir>` | Passed on as `PKG_CONFIG_SYSROOT_DIR`. Turns the MacPorts packages off. |
| `OSXCROSS_PKG_CONFIG_*` | Every other variable with this prefix is passed on without `OSXCROSS_`, as `PKG_CONFIG_*`. |
| `OSXCROSS_PKG_CONFIG_NO_MP_INC=1` | Does not use the MacPorts packages. |
| `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1` | Reads `PKG_CONFIG_*` directly instead of mapping `OSXCROSS_PKG_CONFIG_*`. |

With `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1`, the wrapper always runs `pkg-config`. The  
default search path stays empty unless `PKG_CONFIG_LIBDIR` is set. The same MacPorts rules apply  
to `PKG_CONFIG_PATH` and `PKG_CONFIG_SYSROOT_DIR`.

## Warnings

- `is a no-op`: see [No-op](#no-op).
- `ignoring environment variable 'PKG_CONFIG_PATH'`: your environment has a `PKG_CONFIG_*`  
  variable. Use its `OSXCROSS_PKG_CONFIG_*` equivalent or set  
  `OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1`. The warning appears only if `pkg-config` runs.

## Examples

Compiler and linker flags for `libpng` installed with `osxcross-macports`

```sh
arm64-apple-darwinXX-pkg-config --cflags --libs libpng
```

Packages from your own directory with MacPorts disabled

```sh
OSXCROSS_PKG_CONFIG_PATH="$HOME/mylibs/lib/pkgconfig" OSXCROSS_PKG_CONFIG_NO_MP_INC=1 \
  arm64-apple-darwinXX-pkg-config --libs mylib
```

Set the default directory for `.pc` files

```sh
OSXCROSS_PKG_CONFIG_LIBDIR="$HOME/mylibs/lib/pkgconfig" OSXCROSS_PKG_CONFIG_NO_MP_INC=1 \
  arm64-apple-darwinXX-pkg-config --libs mylib
```

Use the standard `PKG_CONFIG_*` variables

```sh
OSXCROSS_PKG_CONFIG_USE_NATIVE_VARIABLES=1 PKG_CONFIG_PATH="$HOME/mylibs/lib/pkgconfig" \
  arm64-apple-darwinXX-pkg-config --libs mylib
```
