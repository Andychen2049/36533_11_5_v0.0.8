@echo off
REM 设置 C-SKY 编译器路径
set PATH=D:\C-Sky\CDKRepo\Toolchain\CKV2ElfMinilib\V3.10.32\R\bin;%PATH%
echo C-SKY compiler path added to PATH
echo Compiler location: D:\C-Sky\CDKRepo\Toolchain\CKV2ElfMinilib\V3.10.32\R\bin
csky-elfabiv2-gcc.exe --version
echo.
echo You can now run make command
cmd /k
