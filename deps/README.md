# Windows Dependencies for Campus E-Bike

This directory bundles the required Free and Open Source (FOSS) headers, import libraries, and runtime DLLs needed to compile and run **Campus E-Bike** on 64-bit Windows using Microsoft Visual Studio.

---

## Directory Structure

```text
deps/
├── bin/
│   └── x64/
│       ├── Debug/               # Debug DLLs (mysqlpp.dll, libmariadb.dll)
│       ├── Release/             # Release DLLs (mysqlpp.dll, libmariadb.dll)
│       ├── libmariadb.dll       # MariaDB C Connector 64-bit runtime DLL
│       ├── libmysql.dll         # Compatibility alias
│       └── mysqlpp.dll          # MySQL++ 64-bit runtime DLL
├── include/
│   ├── mysql/                   # MariaDB / MySQL C Connector headers (mysql.h, etc.)
│   └── mysql++/                 # MySQL++ C++ wrapper headers (mysql++.h, etc.)
├── lib/
│   └── x64/
│       ├── Debug/               # Debug import libraries (mysqlpp.lib)
│       ├── Release/             # Release import libraries (mysqlpp.lib)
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
3. **Additional Include Directories (All Configurations):**
   ```text
   $(ProjectDir)deps\include\mysql;$(ProjectDir)deps\include\mysql++;$(ProjectDir)deps\include;$(ProjectDir)src;%(AdditionalIncludeDirectories)
   ```
4. **Additional Library Directories (All Configurations):**
   ```text
   $(ProjectDir)deps\lib\x64\$(Configuration);$(ProjectDir)deps\lib\x64;%(AdditionalLibraryDirectories)
   ```
   *(Using `$(Configuration)` automatically links the Debug library when in Debug mode and the Release library when in Release mode!)*
5. **Additional Dependencies (All Configurations):**
   ```text
   mysqlpp.lib;libmariadb.lib;ws2_32.lib;%(AdditionalDependencies)
   ```
6. **Post-Build Event (Command Line - All Configurations):**
   ```cmd
   xcopy /y /d "$(ProjectDir)deps\bin\x64\$(Configuration)\*.dll" "$(OutDir)"
   ```
   *(Or `xcopy /y /d "$(ProjectDir)deps\bin\x64\*.dll" "$(OutDir)"`)*
   *This automatically copies the required DLLs to the output executable directory so running and debugging works immediately without "missing DLL" errors.*
