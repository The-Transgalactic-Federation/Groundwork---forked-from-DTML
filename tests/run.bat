@echo off
rem Changed for Groundwork, from veilednet's Dirt Town Mod Loader 4.1.8. MIT, see LICENSE.
rem Every test, without the game: the loader and its parts run in programs made up for it, in folders of their own.
setlocal
cd /d "%~dp0.."
call tools\vsenv.bat || exit /b 1
rem Build first, every time: an old version.dll says nothing about the objects that the tests link.
call .\build.bat || exit /b 1
ml64 /nologo /c /Fobuild\v4\host_reader.obj tests\host_reader.asm || exit /b 1
cl /nologo /W3 /EHsc /std:c++20 /MT /Fobuild\v4\host.obj /Febuild\v4\host.exe tests\host.cpp build\v4\host_reader.obj || exit /b 1
cl /nologo /W3 /EHsc /std:c++20 /MT /Fobuild\v4\catalog.obj /Febuild\v4\catalog.exe tests\catalog.cpp || exit /b 1
build\v4\catalog.exe || exit /b 1
cl /nologo /O2 /Gy /MT /EHsc /std:c++20 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fobuild\v4\local_board.obj /Febuild\v4\local_board.exe tests\local_board.cpp /link /OPT:REF || exit /b 1
build\v4\local_board.exe || exit /b 1
cl /nologo /O2 /Gy /MT /EHsc /std:c++20 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fobuild\v4\luau_board.obj /Febuild\v4\luau_board.exe tests\luau_board.cpp /link /OPT:REF || exit /b 1
build\v4\luau_board.exe || exit /b 1
python -B tests\luau_board.py || exit /b 1
python -B tests\lists.py || exit /b 1
cl /nologo /W3 /EHsc /std:c++20 /MT /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fobuild\v4\ /Febuild\v4\needs.exe tests\needs.cpp src\manifest.cpp || exit /b 1
build\v4\needs.exe || exit /b 1
cl /nologo /O2 /Gy /MT /EHsc /std:c++20 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /Fobuild\v4\gw_board.obj /Febuild\v4\gw_board.exe tests\gw_board.cpp /link /OPT:REF || exit /b 1
build\v4\gw_board.exe || exit /b 1
cl /nologo /O2 /MT /EHsc /std:c++20 /W3 /DNDEBUG /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE /Ithird_party\imgui-1.92.9-docking /DIMGUI_USER_CONFIG="\"../../src/loader_imconfig.h\"" /Fobuild\v4\gw_frame.obj /Febuild\v4\gw_frame.exe tests\gw_frame.cpp ^
  build\v4\loader.obj build\v4\manifest.obj build\v4\kit.obj build\v4\kit_bring.obj build\v4\kit_light.obj build\v4\ml_api.obj build\v4\mod_config.obj build\v4\mod_dirs.obj build\v4\official.obj build\v4\known_files.obj build\v4\kit_notice.obj ^
  build\v4\luau_bridge.obj build\v4\inspector.obj build\v4\places_service.obj build\v4\groundwork.obj build\v4\groundwork_game.obj build\v4\groundwork_tools.obj build\v4\groundwork_patch.obj build\v4\groundwork_world.obj build\v4\kit_thunks.obj build\v4\groundwork_stubs.obj build\v4\imgui\*.obj user32.lib bcrypt.lib || exit /b 1
python -B tests\own_profile.py build\v4\gw_frame.exe || exit /b 1
cl /nologo /O2 /MT /EHa /std:c++20 /W4 /WX /permissive- /Fobuild\v4\ /Febuild\v4\gw_patch.exe tests\gw_patch.cpp src\groundwork_patch.cpp || exit /b 1
build\v4\gw_patch.exe || exit /b 1
cl /nologo /O2 /MT /EHa /std:c++20 /W4 /WX /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /Fobuild\v4\gw_wheels.obj /Febuild\v4\gw_wheels.exe tests\gw_wheels.cpp || exit /b 1
build\v4\gw_wheels.exe || exit /b 1
rem kit_bring.cpp also names the loader's other files, which gw_stack never calls: they stay unresolved
cl /nologo /O2 /MT /EHa /std:c++20 /W4 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /Fobuild\v4\gw_stack.obj /Febuild\v4\gw_stack.exe tests\gw_stack.cpp /link /FORCE:UNRESOLVED /IGNORE:4006,4088 >build\v4\gw_stack.txt || (type build\v4\gw_stack.txt & exit /b 1)
build\v4\gw_stack.exe || exit /b 1
cl /nologo /O2 /MT /EHsc /std:c++20 /W3 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /DWIN32_LEAN_AND_MEAN /DUNICODE /D_UNICODE /Fobuild\v4\gw_world.obj /Febuild\v4\gw_world.exe tests\gw_world.cpp || exit /b 1
for %%c in (dispatch reversed whole-blocks fault missing-rule missing-call wrong-call same-place duplicate duplicate-later partial off) do build\v4\gw_world.exe %%c || exit /b 1
cl /nologo /W3 /std:c++20 /MT /LD /Fobuild\v4\joins.obj /Febuild\v4\joins.dll tests\joins.cpp || exit /b 1
python -B tests\checker.py || exit /b 1
python -B tests\integration.py
exit /b %errorlevel%
