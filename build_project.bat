@echo off
REM ========================================
REM C-SKY 项目编译脚本
REM ========================================

echo Setting up C-SKY compiler environment...
set PATH=D:\C-Sky\CDKRepo\Toolchain\CKV2ElfMinilib\V3.10.32\R\bin;%PATH%

echo.
echo Compiler path: D:\C-Sky\CDKRepo\Toolchain\CKV2ElfMinilib\V3.10.32\R\bin
echo.
echo Testing compiler...
csky-elfabiv2-gcc.exe --version
echo.
echo ========================================
echo Starting build process...
echo ========================================
echo.

cd /d "E:\TAXIN_CODE\36533_11_5_v0.0.6\36533_11_5\project"
make -f fpv_app_umac4.mk

echo.
echo ========================================
echo Build completed!
echo ========================================
pause
