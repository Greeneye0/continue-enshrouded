@echo off
rem Builds bin\xinput1_4.dll with the VS 2022 Build Tools.
setlocal
cd /d "%~dp0"
call "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist build mkdir build
if not exist bin mkdir bin
ml64 /nologo /c /Fo build\proxy_stubs.obj src\proxy_stubs.asm || exit /b 1
rc /nologo /fo build\version.res src\version.rc || exit /b 1
cl /nologo /std:c++20 /O2 /MT /W4 /utf-8 /EHsc /DUNICODE /D_CRT_SECURE_NO_WARNINGS /Fobuild\ /c src\*.cpp || exit /b 1
link /nologo /DLL /OUT:bin\xinput1_4.dll /DEF:src\xinput1_4.def build\*.obj build\version.res user32.lib kernel32.lib crypt32.lib ws2_32.lib || exit /b 1
rem The same DLL for the Greeneye Loader: greeneye\continue\continue.dll + mod.json.
if not exist bin\loader mkdir bin\loader
copy /y bin\xinput1_4.dll bin\loader\continue.dll >nul || exit /b 1
copy /y mod.json bin\loader\mod.json >nul || exit /b 1
echo Built bin\xinput1_4.dll (standalone) and bin\loader\continue.dll (Greeneye Loader)
