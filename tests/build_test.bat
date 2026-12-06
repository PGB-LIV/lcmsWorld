@echo off
rem Builds one standalone C++ test program with the VS2022 compiler.
rem Usage (from PowerShell or cmd):  tests\build_test.bat <name> [extra .cpp files]
rem   builds tests\<name>.cpp (plus any extra source files, given relative to D:\dev\lcmsWorld)
rem Output: D:\dev\lcmsWorld_test\bin\<name>.exe
rem A "'vswhere.exe' is not recognized" message from vcvars64.bat is harmless.
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist D:\dev\lcmsWorld_test\bin mkdir D:\dev\lcmsWorld_test\bin
cd /d D:\dev\lcmsWorld
cl /nologo /EHsc /std:c++17 /O2 /W3 /I src /Fo:D:\dev\lcmsWorld_test\bin\ /Fe:D:\dev\lcmsWorld_test\bin\%1.exe tests\%1.cpp %2 %3 %4 || exit /b 1
