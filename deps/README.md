# Windows Dependencies for Campus E-Bike

This directory bundles the required Free and Open Source (FOSS) headers, import libraries, and runtime DLLs needed to compile and run **Campus E-Bike** on 64-bit Windows using Microsoft Visual Studio.

---

## Directory Structure

```text
deps/
├── bin/
│   └── x64/
│       ├── libmariadb.dll       # MariaDB C Connector 64-bit runtime DLL
│       ├── libmysql.dll         # Compatibility alias
│       └── mysqlpp.dll          # MySQL++ 64-bit runtime DLL
├── include/
│   ├── mysql/                   # MariaDB / MySQL C Connector headers (mysql.h, etc.)
│   └── mysql++/                 # MySQL++ C++ wrapper headers (mysql++.h, etc.)
├── lib/
│   └── x64/
│       ├── libmariadb.lib       # MariaDB import library
│       ├── libmysql.lib         # Compatibility alias
│       ├── mariadbclient.lib    # MariaDB static client library
│       └── mysqlpp.lib          # MySQL++ import library
└── mysqlpp/                     # Full MySQL++ C++ sources and headers
    └── src/
```

---

## Visual Studio Project Configuration Settings

When configuring your Visual Studio C++ project (`campus_ebike.vcxproj`):

1. **Target Architecture:** `x64` (Release or Debug)
2. **C++ Language Standard:** `ISO C++17 Standard (/std:c++17)`
3. **Additional Include Directories:**
   ```text
   $(ProjectDir)deps\include\mysql;$(ProjectDir)deps\include\mysql++;$(ProjectDir)deps\include;$(ProjectDir)src;%(AdditionalIncludeDirectories)
   ```
4. **Additional Library Directories:**
   ```text
   $(ProjectDir)deps\lib\x64;%(AdditionalLibraryDirectories)
   ```
5. **Additional Dependencies:**
   ```text
   mysqlpp.lib;libmariadb.lib;ws2_32.lib;%(AdditionalDependencies)
   ```
   *(Or `libmysql.lib` if preferred)*
6. **Post-Build Event (Command Line):**
   ```cmd
   xcopy /y /d "$(ProjectDir)deps\bin\x64\*.dll" "$(OutDir)"
   ```
   *This automatically copies the required DLLs to the output executable directory so running and debugging works immediately without "missing DLL" errors.*
