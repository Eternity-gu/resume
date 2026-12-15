@echo off
chcp 65001 >nul
setlocal
rem ============================================================
rem  书籍借阅管理系统 v2 一键编译
rem  依赖：Code::Blocks 自带 MinGW（路径含空格，必须用 8.3 短路径）
rem  产物：BookBorrowSystemV2.exe   界面版（AVL 平衡树）
rem        BookBorrowSystemBST.exe 界面版（普通 BST，用于对比）
rem        test_core.exe           数据层自测程序
rem ============================================================
set MINGW=C:\PROGRA~1\CodeBlocks\MinGW\bin
set PATH=%MINGW%;%PATH%

echo [1/3] 编译界面版（AVL 平衡树）...
gcc -Wall -Wextra -O2 -mwindows -municode -static ^
    -o BookBorrowSystemV2.exe gui.c bst.c storage.c ^
    -lcomctl32 -lcomdlg32 -lgdi32 -luser32
if errorlevel 1 goto fail

echo [2/3] 编译界面版（纯 BST，对比用）...
gcc -Wall -Wextra -O2 -mwindows -municode -static -DUSE_AVL=0 ^
    -o BookBorrowSystemBST.exe gui.c bst.c storage.c ^
    -lcomctl32 -lcomdlg32 -lgdi32 -luser32
if errorlevel 1 goto fail

echo [3/3] 编译数据层自测程序...
gcc -Wall -Wextra -O2 -o test_core.exe test_core.c bst.c storage.c
if errorlevel 1 goto fail

echo.
echo 全部编译成功：
echo   BookBorrowSystemV2.exe    界面版 AVL
echo   BookBorrowSystemBST.exe   界面版 BST（对比树高用）
echo   test_core.exe             数据层自测
goto end

:fail
echo.
echo 编译失败，请检查上方的错误信息。

:end
pause
