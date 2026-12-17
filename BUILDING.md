# Building Nitmod Custom

Requirements: CMake 3.20 or newer. All commands are run from the repository root. Helper scripts live in `tools/toolchains/`.


## Linux x86_64 (native)

```sh
cmake -S src_2.60 -B build/x86_64 -DCMAKE_BUILD_TYPE=Release -DNITMOD_ARCH=x86_64 -DBUILD_TESTING=OFF
cmake --build build/x86_64 -j4
```

Produces `qagame.mp.x86_64.so`, `cgame.mp.x86_64.so` and `ui.mp.x86_64.so`.

## Linux i386 (native, multilib)

```sh
cmake -S src_2.60 -B build/i386 -DCMAKE_BUILD_TYPE=Release -DNITMOD_ARCH=i386 \
  -DNITMOD_REQUIRE_LINUX_I386=ON -DBUILD_TESTING=OFF \
  -DCMAKE_C_FLAGS=-m32 -DCMAKE_CXX_FLAGS=-m32 -DCMAKE_MODULE_LINKER_FLAGS=-m32
cmake --build build/i386 -j4
```

## Portable Linux modules (older glibc) with zig

Modules built on a recent distribution can require a recent glibc. To produce modules that run on older systems, build with [zig](https://ziglang.org/) (0.13.0 was used) as a cross compiler targeting glibc 2.14. Install zig and, if it is not in your PATH, set `ZIG=/path/to/zig`.

x86_64:

```sh
T=$PWD/tools/toolchains
cmake -S src_2.60 -B build/zig-x64 -DCMAKE_BUILD_TYPE=Release -DNITMOD_ARCH=x86_64 -DBUILD_TESTING=OFF \
  -DCMAKE_C_COMPILER=$T/zcc -DCMAKE_CXX_COMPILER=$T/zcxx \
  -DCMAKE_AR=$T/zar -DCMAKE_RANLIB=$T/zranlib
cmake --build build/zig-x64 -j4
```

i386:

```sh
cmake -S src_2.60 -B build/zig-i386 -DCMAKE_BUILD_TYPE=Release -DNITMOD_ARCH=i386 -DBUILD_TESTING=OFF \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/toolchains/toolchain-i386.cmake
cmake --build build/zig-i386 -j4
```

The `zcc*` wrappers drop the linker version script option and answer `-print-file-name` queries so that zig does not link duplicate startup objects. As a consequence the module export table (version script) is not applied.

## macOS (cross-compiled with zig)

```sh
cmake -S src_2.60 -B build/zig-mac -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/toolchains/toolchain-macos.cmake
cmake --build build/zig-mac -j4
```

The wrappers target `x86_64-macos` and turn `-bundle` into `-dynamiclib`. The resulting modules have not been tested on a real macOS system.

## Windows x86 (MinGW-w64 cross-compile)

Install `mingw-w64` (i686), Ninja and CMake:

```sh
cmake -S src_2.60 -B build/win32 -G Ninja \
  -DCMAKE_TOOLCHAIN_FILE=$PWD/tools/toolchains/toolchain-i686-w64-mingw32.cmake \
  -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
  -DNITMOD_BUILD_CGAME=ON -DNITMOD_BUILD_QAGAME=ON -DNITMOD_BUILD_UI=ON
cmake --build build/win32 -j4
```

Produces `qagame_mp_x86.dll`, `cgame_mp_x86.dll` and `ui_mp_x86.dll`.

Known limitation: the Omni-bot interface must use the MSVC calling convention (thiscall) for the Windows build to work with the official Omni-bot DLL. This adaptation is not merged into `src_2.60` yet.

## Tests

Tests are disabled by default and are not needed to compile the mod. Enable them with `-DBUILD_TESTING=ON`.

## Assets

The `pak/` directory contains the mod assets used to build the `.pk3`.
