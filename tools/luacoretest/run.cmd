@rem Tests LuaCore.dll (src\luacore, VanaCore's stand-in for Windower's) outside the game: build\Release\LuaCore.dll bound
@rem to the same patched LuaJIT VanaCore.Core links (build\obj\luajit\Release), and a module DLL that, like Chronicle's
@rem _chronicle.dll, finds Lua only through LuaCore.dll (testmod.c) required and called through it.
@rem
@rem   run.cmd   (after a Release build of VanaCore.LuaCore and VanaCore.Core)
@echo off
setlocal
set "HERE=%~dp0"
set "ROOT=%HERE%..\..\"
set "LUAJIT=%ROOT%build\obj\luajit\Release"
if not exist "%LUAJIT%\lua51.lib" (
    echo luacoretest: no %LUAJIT%\lua51.lib: build VanaCore.Core in Release first
    exit /b 1
)
if not exist "%ROOT%build\Release\LuaCore.dll" (
    echo luacoretest: no build\Release\LuaCore.dll: build VanaCore.LuaCore in Release first
    exit /b 1
)

where cl >nul 2>nul
if not errorlevel 1 goto :have_compiler
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
for /f "usebackq delims=" %%i in (`"%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
:have_compiler
set "OUT=%ROOT%build\obj\luacoretest"
if not exist "%OUT%" mkdir "%OUT%"
copy /y "%ROOT%build\Release\LuaCore.dll" "%OUT%\" >nul || exit /b 1
cl /nologo /MT /O1 /LD "%HERE%testmod.c" /Fo"%OUT%\testmod.obj" /link /OUT:"%OUT%\testmod.dll" >nul || exit /b 1
cl /nologo /MT /O1 /I "%LUAJIT%\src" /I "%ROOT%src\shared" "%HERE%luacore_test.c" /Fo"%OUT%\luacore_test.obj" /link "%LUAJIT%\lua51.lib" /OUT:"%OUT%\luacore_test.exe" >nul || exit /b 1
"%OUT%\luacore_test.exe" "%OUT%"
