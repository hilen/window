@echo off
call "%ProgramFiles(x86)%\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" || exit /b 1
set "SDL=target\SDL3-3.4.18"
cmake -S %SDL% -B target\windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDL_SHARED=ON -DSDL_STATIC=OFF -DSDL_TEST_LIBRARY=OFF || exit /b 1
cmake --build target\windows --target SDL3-shared -j 6 || exit /b 1
cl /std:c17 /utf-8 /I%SDL%\include /Inative /c native\window.c /Fotarget\window.obj || exit /b 1
if not exist target\package mkdir target\package
lib /out:target\package\hilen_window.lib target\window.obj || exit /b 1
set "PATH=C:\msys64\ucrt64\bin;%PATH%"
if exist C:\msys64\ucrt64\bin\gcc.exe (
    C:\msys64\ucrt64\bin\gcc.exe -std=c17 -O2 -I%SDL%\include -Inative -c native\window.c -o target\window.o || exit /b 1
    C:\msys64\ucrt64\bin\ar.exe rcs target\package\libhilen_window.a target\window.o || exit /b 1
)
for %%f in (native\hilen_window.h native\hilen_window_shortcuts.h native\hilen_window_windows.h target\windows\SDL3.lib target\windows\SDL3.dll %SDL%\LICENSE.txt) do copy /y %%f target\package\ || exit /b 1
cl /std:c17 /utf-8 /I%SDL%\include /Inative tests\window.c target\package\hilen_window.lib target\windows\SDL3.lib /Fotarget\test.obj /Fetarget\windows\test-window.exe
