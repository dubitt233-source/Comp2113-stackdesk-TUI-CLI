# FTXUI (vendored, header-only)

This directory contains the third-party terminal UI library used by the full-screen
interface in `tui_app.cpp`. It is committed to the repository on purpose: the project
specification requires that every external header-only library be self-contained inside
the repository and build without root installation or a package manager, so `make` on
the CS Academy server is the only build step.

| Item | Value |
| --- | --- |
| Library | [FTXUI](https://github.com/ArthurSonzogni/FTXUI) — Functional Terminal (X) User Interface |
| Version | 7.0.3 (`f921fad`), released 2026-08-06 |
| Distribution | `ftxui-amalgamated.zip` from the v7.0.3 GitHub release |
| File | `ftxui_all.hpp`, 665,037 bytes, SHA-256 `3344f4beee8b4f360056fc9f9102afe7cea07844a1e25e2c91528811f2819e50` |
| License | MIT — see `LICENSE` in this directory |
| Requirements | C++17, threads (`-pthread`); POSIX terminal on Linux, Win32 console on Windows |
| Used by | `tui_app.cpp` only |

## Why the amalgamated file

FTXUI is distributed as a header-only library. The amalgamated release packs the whole
library (elements, components, screen handling, Win32/POSIX back ends) into the single
header `ftxui_all.hpp`, which means the repository needs no submodule, no CMake, no
`git clone` during the build and no installed package. The header is included from
exactly one translation unit with `#define FTXUI_IMPLEMENTATION`, the documented
single-implementation pattern for single-header libraries (the same pattern as `stb` and
`doctest`):

~~~cpp
#define FTXUI_IMPLEMENTATION
#include "third_party/ftxui/ftxui_all.hpp"
~~~

The header is included by its repository-relative path, so the Makefile needs no include
flag and even a plain `g++ -std=c++17 *.cpp` from the repository root finds it. The
`Makefile` adds `-pthread` for the standard threading primitives; FTXUI needs no other
library on Linux.

## Updating

Download a newer `ftxui-amalgamated.zip` from the upstream releases page, replace
`ftxui_all.hpp` and `LICENSE`, and update the table above with the new version, size and
SHA-256 (`sha256sum ftxui_all.hpp`). Do not edit the header itself; if a compiler
workaround is needed, handle it in `Makefile` or in `tui_app.cpp`.

## Windows note

On Windows/MinGW the header redefines `NOMINMAX`, which MinGW's libstdc++ already
defines, so GCC reports a pedantic error in that third-party header under
`-pedantic-errors`. The `Makefile` therefore relaxes `-pedantic-errors` for the single
translation unit that includes the header on Windows only; the Linux build used by the
graders stays fully strict.
