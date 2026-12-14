@echo off
rem Gercek Rastgele Sifre - Windows uygulamasi derleme betigi (llvm-mingw / MinGW)
cd /d "%~dp0"
where clang >nul 2>nul && (set CC=clang) || (set CC=gcc)

windres kaynak.rc -O coff -o kaynak.o || goto hata
%CC% -O2 -Wall -Wextra -std=gnu11 -static -mwindows -o sifre.exe arayuz.c entropi.c kaynak.o ^
    -lbcrypt -lpdh -lmsimg32 -ldwmapi -lgdi32 -luser32 || goto hata
del kaynak.o
echo sifre.exe hazir.
exit /b 0

:hata
echo Derleme BASARISIZ.
exit /b 1
