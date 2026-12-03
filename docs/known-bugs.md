# Known bugs

## Precompiled headers need `-c` or `-x<lang>-header`

A header compiled with GCC, or with Clang and the libstdc++ of [`build_gcc.sh`](building/gcc.md),  
fails to link if the command line has neither `-c` nor `-x<lang>-header`.

This affects `x86_64-apple-darwinXX-gcc`, `x86_64-apple-darwinXX-g++`, `-stdlib=gcc-libstdc++` (extension)  
and `x86_64-apple-darwinXX-clang++-gstdc++`.

The wrapper adds linker options for these cases, such as `-Wl,-no_compact_unwind` and the libraries  
of the GCC runtime. It leaves them out only if it sees `-x<lang>-header`. Otherwise the compiler  
tries to link the header and reports a missing `_main`:

```text
$ x86_64-apple-darwinXX-gcc test.h
Undefined symbols for architecture x86_64:
  "_main", referenced from:
     implicit entry/start for main executable
ld: symbol(s) not found for architecture x86_64
collect2: error: ld returned 1 exit status
```

**Workaround:** add `-c` or `-x<lang>-header` to the compiler options.

```sh
x86_64-apple-darwinXX-clang++-gstdc++ test.hpp               # fails
x86_64-apple-darwinXX-clang++-gstdc++ -x c++-header test.hpp # works
x86_64-apple-darwinXX-clang++-gstdc++ test.hpp -c            # works
x86_64-apple-darwinXX-g++ test.hpp -c                        # works
```
