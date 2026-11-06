@echo off
rem VS ships clang-cl only; --driver-mode=gcc gives the same driver GNU-style flags.
if exist "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe" (
  "%ProgramFiles%\Microsoft Visual Studio\18\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe" --driver-mode=gcc %*
) else (
  "%ProgramFiles%\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe" --driver-mode=gcc %*
)
