# Building compiler-rt

[compiler-rt](https://compiler-rt.llvm.org) is the runtime library of Clang.

Clang links it automatically when a program needs it, for example for `__builtin_available` or  
`-fsanitize=address`.

To build compiler-rt for macOS targets, run [`build_compiler_rt.sh`](#build-and-install).

The script needs a finished [`./build.sh`](osxcross.md#build-and-install), `git` and `cmake`.  
It does not run on macOS hosts.

## Build and install

```sh
./build_compiler_rt.sh
```

The script uses the first `clang` in `PATH` and clones the matching branch of  
[llvm-project](https://github.com/llvm/llvm-project): `release/<major>.x`, or `main` for a
development version of Clang.  

It builds every architecture of your OSXCross installation.

It installs into the resource directory of that Clang (`lib/clang/<major>/lib/darwin` and  
`lib/clang/<major>/include/sanitizer`). If it cannot write there, for example for a Clang in `/usr`,  
it prints the commands to run with `sudo` instead.

After upgrading or replacing Clang, run the script again to install the matching runtimes.

## Variables

| Variable | Default | Effect |
| --- | --- | --- |
| `ENABLE_COMPILER_RT_INSTALL=1` | not set | Install even if the script would print the commands. |
| `DISABLE_PARALLEL_ARCH_BUILD=1` | not set | Build the architectures one after another. |
| `JOBS=<num>` | number of CPUs | Parallel jobs. |
| `OCDEBUG=1` | not set | Show the full build commands. |

## Check the installation

Check that Clang finds the macOS builtins archive and that it contains your target architecture.

```sh
runtime=$(arm64-apple-darwinXX-clang -print-file-name=libclang_rt.osx.a)
arm64-apple-darwinXX-lipo -info "$runtime"
```

## Sanitizers

Clang supports the sanitizers below on macOS for arm64 and x86_64.  
The exact set depends on the Clang version and SDK.

| Sanitizer | Clang option |
| --- | --- |
| AddressSanitizer | `-fsanitize=address` |
| LeakSanitizer | `-fsanitize=leak` |
| ThreadSanitizer | `-fsanitize=thread` |
| UndefinedBehaviorSanitizer | `-fsanitize=undefined` |
| RealtimeSanitizer | `-fsanitize=realtime` |
| TypeSanitizer | `-fsanitize=type` |

Use the sanitizer option when compiling and linking. To see which runtime a binary loads, use  
`arm64-apple-darwinXX-otool -L`.

### AddressSanitizer example

Build a test program with a heap buffer overflow and copy the matching ASan runtime alongside it.

```sh
cat > test.c <<'EOF'
#include <stdlib.h>
int main(int argc, char **argv) {
  int *a = malloc(4 * sizeof(int));
  a[argc + 3] = 0; /* Heap buffer overflow. */
  free(a);
  return 0;
}
EOF

arm64-apple-darwinXX-clang -fsanitize=address -g test.c -o test
runtime=$(arm64-apple-darwinXX-clang -print-file-name=libclang_rt.asan_osx_dynamic.dylib)
cp "$runtime" .
```

Copy `test` and `libclang_rt.asan_osx_dynamic.dylib` into the same directory on the Mac and run  
`./test`. Clang adds `@executable_path` to the runtime search path, so the executable can find  
the library next to it.

```text
==1234==ERROR: AddressSanitizer: heap-buffer-overflow on address [...]
```

See [debugging](../using/debugging.md) for backtraces with file names and line numbers.
