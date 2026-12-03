# Debugging

## The wrapper

`OCDEBUG=1` prints the options the wrapper parsed, the call it got (`-->`), the command it runs  
(`<--`) and the time it spent. `OCDEBUG=2` adds the SDK with its version and deployment targets, the  
target triple, the compiler and the C++ library.

The build scripts run with `set -x` for `OCDEBUG=1`.

```sh
OCDEBUG=1 arm64-apple-darwinXX-clang -c test.c -o test.o
OCDEBUG=2 arm64-apple-darwinXX-clang -c test.c -o test.o
```

## Debugging a built app

You can debug a built program on a Mac with `lldb` or `gdb`. The debug information goes into a  
`.dSYM` bundle, which `dsymutil` creates on the host.

[`./build.sh`](../building/osxcross.md#build-and-install) links `<triple>-dsymutil` to the `dsymutil` or  
`llvm-dsymutil` in your `PATH`.  
Install LLVM before you build OSXCross.

1. Build with `-g`. `dsymutil` reads the debug information from the object files, so they must still  
   exist when it runs. `clang -g test.c -o test` in one step deletes its temporary object file, and  
   `dsymutil` then reports "unable to open object file". Compile with `-c` first, or add  
   `-save-temps`.
2. With LTO, add `-Wl,-object_path_lto,lto.o` to the link command. The linker then keeps the object  
   file of the LTO result.
3. Run `dsymutil <binary>` after the link. It creates `<binary>.dSYM`.
4. Copy the binary and the `<binary>.dSYM` folder to the Mac and debug as usual.

`strip` invalidates the code signature that the linker writes and prints a warning.  
OSXCross has no `codesign`. Its implementation is planned.

```sh
arm64-apple-darwinXX-clang -g -c test.c -o test.o
arm64-apple-darwinXX-clang test.o -o test
arm64-apple-darwinXX-dsymutil test
```

With LTO:

```sh
arm64-apple-darwinXX-clang -g -O2 -flto test.c -o test -Wl,-object_path_lto,lto.o
arm64-apple-darwinXX-dsymutil test
```
