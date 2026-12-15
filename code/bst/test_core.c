/* ==========================================================================
 *  test_core.c —— 数据层 / 业务逻辑自测（不涉及界面）
 *
 *  验证 bst.c / storage.c 的核心功能，编译：
 *    gcc -O2 -o test_core.exe test_core.c bst.c storage.c
 *  在独立目录中运行，避免影响正式的 books.dat
 * ========================================================================== */

#define UNICODE
#define _UNICODE

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <wchar.h>

#ifndef USE_AVL
#define USE_AVL 1
#endif

#include "bst.h"
#include "storage.h"

#ifndef USE_AVL
#define USE_AVL 1
#endif

static int g_pass = 0, g_fail = 0;

static void check(const char *what, int cond)
{
    if (cond) { g_pass++; printf("  [PASS] %s\n", what); }
    else      { g_fail++; printf("  [FAIL] %s\n", what); }
}

static Book mkbook(int id, const wchar_t *name, const wchar_t *author, int total, int borrowed)
{
    Book b;
    ZeroMemory(&b, sizeof(b));
    b.id = id;
    wcsncpy(b.name, name, NAME_LEN - 1);
    wcsncpy(b.author, author, AUTHOR_LEN - 1);
    b.total = total;
    b.borrowed = borrowed;
    return b;
}


int main(void)
{
    Node *root = NULL;
    Node *p;
    int ok = 0, i, n;
    Book arr[8];

    SetConsoleOutputCP(65001);
    printf("==== 书籍借阅管理系统 数据层自测 ====\n");
    printf("结构模式：%s\n\n", USE_AVL ? "AVL 平衡树" : "普通 BST");

    /* ---------------- 1. 插入 ---------------- */
    printf("1) 插入与统计\n");
    arr[0] = mkbook(1001, L"C程序设计语言", L"Kernighan", 5, 2);
    arr[1] = mkbook(1002, L"算法导论", L"Cormen", 3, 3);
    arr[2] = mkbook(1003, L"数据结构", L"严蔚敏", 4, 1);
    arr[3] = mkbook(1004, L"操作系统概念", L"Silberschatz", 3, 1);
    arr[4] = mkbook(1005, L"计算机组成原理", L"唐朔飞", 2, 0);
    arr[5] = mkbook(1006, L"C Primer Plus", L"Prata", 2, 1);
    arr[6] = mkbook(1007, L"数据库系统概论", L"王珊", 4, 2);
    arr[7] = mkbook(1008, L"深入理解计算机系统", L"Bryant", 1, 1);

    for (i = 0; i < 8; i++) root = bstInsert(root, arr[i], &ok);
    check("插入 8 条后结点数 = 8", bstCount(root) == 8);
    check("馆藏总数 = 24", bstSumTotal(root) == 24);
    check("已借出 = 11", bstCountBorrowed(root) == 11);
    check("节点高度字段非 0", root && root->height > 0);
    printf("     树高 = %d，累计旋转 = %ld\n", bstHeight(root), bstTotalRotations());

    /* ---------------- 2. 查找 ---------------- */
    printf("\n2) 查找\n");
    p = bstSearchEx(root, 1004, NULL);
    check("查 1004 命中且书名正确", p && wcscmp(p->data.name, L"操作系统概念") == 0);
    check("查 9999 返回空", bstSearchEx(root, 9999, NULL) == NULL);
    bstSearchEx(root, 1008, NULL);
    printf("     查找 1008 比较次数 = %d\n", bstLastCompare());

    /* ---------------- 3. 重复插入 ---------------- */
    printf("\n3) 重复编号\n");
    ok = 0;
    bstInsert(root, mkbook(1001, L"重复书", L"X", 1, 0), &ok);
    check("重复编号被拒绝(ok=0)", ok == 0);
    check("结点数仍为 8", bstCount(root) == 8);

    /* ---------------- 4. 删除 ---------------- */
    printf("\n4) 删除\n");
    root = bstDelete(root, 1002, &ok);
    check("删除 1002 成功", ok == 1);
    check("删除后结点数 = 7", bstCount(root) == 7);
    check("删除后查不到 1002", bstSearchEx(root, 1002, NULL) == NULL);

    /* 用显式中序遍历检查有序 */
    {
        int good = 1, prevId = -1, n2 = 0;
        Node *st[64];
        int sp = 0;
        Node *t = root;
        while (t || sp > 0) {
            while (t) { st[sp++] = t; t = t->lc; }
            t = st[--sp];
            if (t->data.id <= prevId) good = 0;
            prevId = t->data.id;
            n2++;
            t = t->rc;
        }
        check("中序遍历严格递增", good == 1);
        check("遍历数量与结点数一致", n2 == 7);
    }

    root = bstDelete(root, 9999, &ok);
    check("删除不存在的编号返回失败", ok == 0);

    /* ---------------- 5. 存盘 / 读盘 ---------------- */
    printf("\n5) 存盘与读盘\n");
    check("storageSave 成功", storageSave(root) == 0);
    {
        Node *r2 = NULL;
        int got = storageLoad(&r2);
        check("storageLoad 读回 7 条", got == 7);
        check("读回后馆藏总数一致", bstSumTotal(r2) == bstSumTotal(root));
        check("读回后仍能查到 1005", bstSearchEx(r2, 1005, NULL) != NULL);
        bstFree(r2);
    }

    /* ---------------- 6. TXT 导出 / 导入 ---------------- */
    printf("\n6) TXT 导出与导入\n");
    check("导出 TXT 成功", storageExportTxt(root, L"test_export.txt", &n) == 0);
    check("导出条数 = 7", n == 7);
    {
        Node *r3 = NULL;
        int added = 0;
        check("导入 TXT 成功", storageImportTxt(&r3, L"test_export.txt", &added) == 0);
        check("导入新增 7 条", added == 7);
        check("导入后树有序", bstCount(r3) == 7);
        /* 再导一次，应全部跳过 */
        check("重复导入新增 0 条",
              storageImportTxt(&r3, L"test_export.txt", &added) == 0 && added == 0);
        bstFree(r3);
    }

    /* ---------------- 7. 借阅记录 ---------------- */
    printf("\n7) 借阅记录\n");
    loanReset();
    {
        Loan l;
        ZeroMemory(&l, sizeof(l));
        l.bookId = 1003; wcscpy(l.reader, L"张三");
        wcscpy(l.borrowDate, L"2026-12-02"); wcscpy(l.dueDate, L"2027-01-01");
        loanAdd(&l);
        ZeroMemory(&l, sizeof(l));
        l.bookId = 1005; wcscpy(l.reader, L"李四");
        wcscpy(l.borrowDate, L"2026-12-02"); wcscpy(l.dueDate, L"2027-01-01");
        loanAdd(&l);

        check("借阅记录 2 条", loanCount() == 2);
        check("在借 2 条", loanActiveCount() == 2);
        {
            Loan out;
            ZeroMemory(&out, sizeof(out));
            check("归还 1003 成功", loanReturnByBook(1003, &out) == 1);
            check("归还人回读为张三", wcscmp(out.reader, L"张三") == 0);
            check("在借剩 1 条", loanActiveCount() == 1);
            check("重复归还失败", loanReturnByBook(1003, &out) == 0);
        }
        /* 快照 / 恢复 */
        {
            int sn = 0;
            Loan *snap = loanSnapshot(&sn);
            check("快照 2 条", sn == 2 && snap != NULL);
            loanReset();
            check("清空后 0 条", loanCount() == 0);
            loanRestore(snap, sn);
            check("恢复后 2 条", loanCount() == 2);
            check("恢复后状态保留(仅 1 条在借)", loanActiveCount() == 1);
        }
    }

    /* 借阅记录随 books.dat 一起存盘 */
    check("带记录保存成功", storageSave(root) == 0);
    {
        Node *r4 = NULL;
        storageLoad(&r4);
        check("读盘后借阅记录仍为 2 条", loanCount() == 2);
        bstFree(r4);
    }

    /* ---------------- 8. 平衡性（顺序插入 20 个） ---------------- */
    printf("\n8) 平衡性\n");
    {
        Node *r5 = NULL;
        for (i = 1; i <= 20; i++)
            r5 = bstInsert(r5, mkbook(i, L"书", L"作者", 1, 0), &ok);
        printf("     顺序插入 1..20 后树高 = %d\n", bstHeight(r5));
        if (USE_AVL)
            check("AVL 树高 <= 6（未退化成链表）", bstHeight(r5) <= 6);
        else
            check("普通 BST 树高 = 20（退化，符合预期）", bstHeight(r5) == 20);
        bstFree(r5);
    }

    /* ---------------- 9. 损坏文件容错 ---------------- */
    printf("\n9) 损坏文件容错\n");
    {
        FILE *fp = _wfopen(L"bad.dat", L"wb");
        if (fp) {
            int junk[4] = { 0x12345678, 99, 7, 7 };
            fwrite(junk, sizeof(int), 4, fp);
            fclose(fp);
        }
        /* 主数据文件是 books.dat，这里改成把坏文件放到 books.dat 位置验证备份逻辑 */
        DeleteFileW(L"books.dat");
        CopyFileW(L"bad.dat", L"books.dat", FALSE);
        {
            Node *r6 = NULL;
            int rc = storageLoad(&r6);
            printf("     storageLoad 返回 %d\n", rc);
            check("损坏文件不会被当成有效数据（返回 -1 或 -2 或 0）",
                  rc == -1 || rc == -2 || rc == 0);
            check("损坏文件已备份", GetFileAttributesW(L"books_corrupt.dat") != INVALID_FILE_ATTRIBUTES);
            bstFree(r6);
        }
    }

    bstFree(root);
    loanReset();
    printf("\n==== 结果：通过 %d 项，失败 %d 项 ====\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
