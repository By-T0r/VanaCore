@rem Tests LuaCore.dll (src\luacore, VanaCore's stand-in for Windower's) outside the game, and against Windower's own:
@rem
@rem  1. luacore_exports.py: VanaCore's LuaCore.dll exports the Lua functions vanacore\luacore_api.h lists, and they are
@rem     the ones Windower's LuaCore.dll exports, no more and no less; paritymod.dll calls every one of them.
@rem  2. parity.lua under VanaCore's LuaCore.dll, bound to VanaCore's LuaJIT (build\obj\luajit\Release, what
@rem     VanaCore.Core links): two module DLLs that find Lua only through LuaCore.dll, testmod.dll as Chronicle's
@rem     _chronicle.dll does it (GetProcAddress) and paritymod.dll as XICamera's does (LuaCore.dll's import library),
@rem     required and called. It must run through.
@rem  3. The same under Windower's own LuaCore.dll, its Lua and all, and the two transcripts must be the same line for
@rem     line (build\obj\luacoretest\vanacore.txt, windower.txt).
@rem
@rem   run.cmd [Windower folder]   (after a Release build of VanaCore.LuaCore and VanaCore.Core)
@rem
@rem The Windower folder is the one with plugins\LuaCore.dll (or set VANACORE_WINDOWER). Without one, 1 and 3 skip the
@rem comparison with Windower's.
@echo off
setlocal
set "HERE=%~dp0"
set "ROOT=%HERE%..\..\"
set "LUAJIT=%ROOT%build\obj\luajit\Release"
set "RELEASE=%ROOT%build\Release"
if not exist "%LUAJIT%\lua51.lib" (
    echo luacoretest: no %LUAJIT%\lua51.lib: build VanaCore.Core in Release first
    exit /b 1
)
if not exist "%RELEASE%\LuaCore.lib" (
    echo luacoretest: no build\Release\LuaCore.dll and .lib: build VanaCore.LuaCore in Release first
    exit /b 1
)
set "WINDOWER=%~1"
if "%WINDOWER%"=="" set "WINDOWER=%VANACORE_WINDOWER%"
set "THEIRS="
if not "%WINDOWER%"=="" (
    if not exist "%WINDOWER%\plugins\LuaCore.dll" (
        echo luacoretest: no plugins\LuaCore.dll in %WINDOWER%
        exit /b 1
    )
    set "THEIRS=%WINDOWER%\plugins\LuaCore.dll"
)

where cl >nul 2>nul
if not errorlevel 1 goto :have_compiler
set "VSWHERE=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
set "VSDIR="
for /f "usebackq delims=" %%i in (`call "%VSWHERE%" -latest -products * -property installationPath`) do set "VSDIR=%%i"
if not defined VSDIR (
    echo luacoretest: no Visual Studio found ^(vswhere^)
    exit /b 1
)
rem vcvars32.bat runs vswhere.exe by name: from the Installer folder
set "PATH=%ProgramFiles(x86)%\Microsoft Visual Studio\Installer;%PATH%"
call "%VSDIR%\VC\Auxiliary\Build\vcvars32.bat" >nul
:have_compiler
set "OUT=%ROOT%build\obj\luacoretest"
if not exist "%OUT%" mkdir "%OUT%"
copy /y "%RELEASE%\LuaCore.dll" "%OUT%\" >nul || exit /b 1
set "CL_FLAGS=/nologo /MT /O1 /W3 /I "%LUAJIT%\src" /I "%ROOT%src\shared""
cl %CL_FLAGS% /LD "%HERE%testmod.c" /Fo"%OUT%\testmod.obj" /link /OUT:"%OUT%\testmod.dll" >"%OUT%\build.log" || goto :build_failed
cl %CL_FLAGS% /LD "%HERE%paritymod.c" /Fo"%OUT%\paritymod.obj" /link "%RELEASE%\LuaCore.lib" /OUT:"%OUT%\paritymod.dll" >>"%OUT%\build.log" || goto :build_failed
cl %CL_FLAGS% "%HERE%luacore_test.c" /Fo"%OUT%\luacore_test.obj" /link "%LUAJIT%\lua51.lib" /OUT:"%OUT%\luacore_test.exe" >>"%OUT%\build.log" || goto :build_failed

rem The first python on PATH that runs (as lint.bat finds it), else the py launcher
set "PY="
for /f "delims=" %%p in ('where python 2^>nul') do if not defined PY "%%p" --version >nul 2>&1 && set PY="%%p"
if not defined PY py -3 --version >nul 2>&1 && set "PY=py -3"
if not defined PY (
    echo luacoretest: Python 3 isn't installed
    exit /b 1
)
set "FAILED="
if defined THEIRS (
    %PY% -I "%HERE%luacore_exports.py" "%OUT%\LuaCore.dll" "%OUT%\paritymod.dll" "%ROOT%src\shared\vanacore\luacore_api.h" "%THEIRS%" || set "FAILED=1"
) else (
    %PY% -I "%HERE%luacore_exports.py" "%OUT%\LuaCore.dll" "%OUT%\paritymod.dll" "%ROOT%src\shared\vanacore\luacore_api.h" || set "FAILED=1"
)

"%OUT%\luacore_test.exe" vanacore "%OUT%\LuaCore.dll" "%OUT%" "%HERE%parity.lua" >"%OUT%\vanacore.txt"
if errorlevel 1 (
    echo luacoretest: FAIL: parity.lua under VanaCore's LuaCore.dll
    exit /b 1
)
echo luacoretest: parity.lua ran under VanaCore's LuaCore.dll ^(build\obj\luacoretest\vanacore.txt^)
if not defined THEIRS (
    echo luacoretest: no Windower folder: not compared with Windower's LuaCore.dll
    goto :done
)
"%OUT%\luacore_test.exe" windower "%THEIRS%" "%OUT%" "%HERE%parity.lua" >"%OUT%\windower.txt"
if errorlevel 1 (
    echo luacoretest: FAIL: parity.lua under Windower's LuaCore.dll
    exit /b 1
)
rem Lines starting "known difference" are where Windower's Lua (PUC Lua 5.1) and VanaCore's (LuaJIT) are known to
rem differ: shown, not compared. Every other line must be the same.
findstr /v /b /c:"known difference" "%OUT%\windower.txt" >"%OUT%\windower.compared.txt"
findstr /v /b /c:"known difference" "%OUT%\vanacore.txt" >"%OUT%\vanacore.compared.txt"
fc /n "%OUT%\windower.compared.txt" "%OUT%\vanacore.compared.txt" >"%OUT%\differences.txt"
if errorlevel 1 (
    type "%OUT%\differences.txt"
    echo luacoretest: FAIL: VanaCore's LuaCore.dll gave lines Windower's didn't ^(windower against vanacore above^)
    exit /b 1
)
for /f %%n in ('find /c /v "" ^<"%OUT%\vanacore.compared.txt"') do echo luacoretest: the same %%n lines under Windower's LuaCore.dll and VanaCore's
for /f "tokens=1* delims=:" %%a in ('findstr /b /c:"known difference" "%OUT%\windower.txt"') do echo luacoretest: %%a, Windower's:%%b
for /f "tokens=1* delims=:" %%a in ('findstr /b /c:"known difference" "%OUT%\vanacore.txt"') do echo luacoretest: %%a, VanaCore's:%%b
:done
if defined FAILED exit /b 1
echo luacoretest: ok
exit /b 0

:build_failed
type "%OUT%\build.log"
echo luacoretest: the test modules didn't build
exit /b 1
