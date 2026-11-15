# Toolchain de cross-compilation Windows 32 bits (MinGW-w64 i686)
# Utilise pour produire les modules ET x86 (.dll PE32).
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR i686)

# Compilateurs
set(CMAKE_C_COMPILER   i686-w64-mingw32-gcc)
set(CMAKE_CXX_COMPILER i686-w64-mingw32-g++)
set(CMAKE_RC_COMPILER  i686-w64-mingw32-windres)

# Outils binutils
set(CMAKE_AR      i686-w64-mingw32-ar)
set(CMAKE_RANLIB  i686-w64-mingw32-ranlib)
set(CMAKE_STRIP   i686-w64-mingw32-strip)
set(CMAKE_NM      i686-w64-mingw32-nm)
set(CMAKE_OBJDUMP i686-w64-mingw32-objdump)
set(CMAKE_OBJCOPY i686-w64-mingw32-objcopy)

# Racine sysroot : uniquement les en-tetes/bibliotheques cible.
set(CMAKE_FIND_ROOT_PATH /usr/i686-w64-mingw32)
set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_PACKAGE ONLY)

# Pas de resolution de chemins hote dans le sysroot cible.
set(CMAKE_SYSROOT /usr/i686-w64-mingw32)
