/* ============ storage.c  文件持久化 / 借阅记录 / 操作日志实现 ============ */
#include "storage.h"

#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <stdarg.h>

#define DATA_FILE   L"books.dat"
#define TMP_FILE    L"books.dat.tmp"
#define BAK_FILE    L"books_corrupt.dat"
#define LOG_FILE    "log.txt"

/* 文件魔数：'B''K''S''P' */
#define FILE_MAGIC  0x50534B42
#define FILE_VER    2

/* ------------------------------ 借阅记录表 ------------------------------ */
typedef struct {
    Loan *arr;
    int   n;
    int   cap;
    int   nextId;
} LoanTable;

static LoanTable g_loans = { NULL, 0, 0, 1 };

static int loanGrow(void)
{
    int cap = g_loans.cap ? g_loans.cap * 2 : 64;
    Loan *p = (Loan *)realloc(g_loans.arr, sizeof(Loan) * (size_t)cap);
    if (!p) return 0;
    g_loans.arr = p;
    g_loans.cap = cap;
    return 1;
}

int loanCount(void) { return g_loans.n; }

Loan *loanAt(int i)
{
    if (i < 0 || i >= g_loans.n) return NULL;
    return &g_loans.arr[i];
}

void loanAdd(const Loan *l)
{
    if (g_loans.n >= g_loans.cap && !loanGrow()) return;
    g_loans.arr[g_loans.n] = *l;
    if (g_loans.arr[g_loans.n].id <= 0)
        g_loans.arr[g_loans.n].id = g_loans.nextId++;
    else if (g_loans.arr[g_loans.n].id >= g_loans.nextId)
        g_loans.nextId = g_loans.arr[g_loans.n].id + 1;
    g_loans.arr[g_loans.n].returned = l->returned;
    g_loans.n++;
}

int loanReturnByBook(int bookId, Loan *out)
{
    int i;
    for (i = 0; i < g_loans.n; i++) {
        if (g_loans.arr[i].bookId == bookId && !g_loans.arr[i].returned) {
            g_loans.arr[i].returned = 1;
            if (out) *out = g_loans.arr[i];
            return 1;
        }
    }
    return 0;
}

int loanActiveCount(void)
{
    int i, c = 0;
    for (i = 0; i < g_loans.n; i++)
        if (!g_loans.arr[i].returned) c++;
    return c;
}

void loanReset(void)
{
    free(g_loans.arr);
    g_loans.arr = NULL;
    g_loans.n = g_loans.cap = 0;
    g_loans.nextId = 1;
}

Loan *loanSnapshot(int *n)
{
    Loan *p;
    *n = g_loans.n;
    if (g_loans.n == 0) return NULL;
    p = (Loan *)malloc(sizeof(Loan) * (size_t)g_loans.n);
    if (!p) { *n = 0; return NULL; }
    memcpy(p, g_loans.arr, sizeof(Loan) * (size_t)g_loans.n);
    return p;
}

void loanRestore(Loan *arr, int n)
{
    loanReset();
    if (!arr || n <= 0) { free(arr); return; }
    g_loans.arr = arr;
    g_loans.n   = n;
    g_loans.cap = n;
    {
        int i;
        for (i = 0; i < n; i++)
            if (g_loans.arr[i].id >= g_loans.nextId)
                g_loans.nextId = g_loans.arr[i].id + 1;
    }
}

/* -------------------------------- 日志 -------------------------------- */
void logInit(void)
{
    FILE *fp = fopen(LOG_FILE, "a");
    if (fp) {
        SYSTEMTIME st;
        GetLocalTime(&st);
        fprintf(fp, "\n===== 会话开始 %04d-%02d-%02d %02d:%02d:%02d =====\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond);
        fclose(fp);
    }
}

/* 宽字符 → UTF-8 */
static char *toUtf8(const wchar_t *w)
{
    int need = WideCharToMultiByte(CP_UTF8, 0, w, -1, NULL, 0, NULL, NULL);
    char *buf = (char *)malloc((size_t)need + 1);
    if (!buf) return NULL;
    WideCharToMultiByte(CP_UTF8, 0, w, -1, buf, need, NULL, NULL);
    buf[need] = '\0';
    return buf;
}

void logWrite(const wchar_t *fmt, ...)
{
    wchar_t wbuf[1024];
    va_list ap;
    char *u8;
    FILE *fp;
    SYSTEMTIME st;

    va_start(ap, fmt);
    _vsnwprintf(wbuf, 1023, fmt, ap);
    wbuf[1023] = L'\0';
    va_end(ap);

    u8 = toUtf8(wbuf);
    if (!u8) return;

    GetLocalTime(&st);
    fp = fopen(LOG_FILE, "a");
    if (fp) {
        fprintf(fp, "[%04d-%02d-%02d %02d:%02d:%02d] %s\n",
                st.wYear, st.wMonth, st.wDay, st.wHour, st.wMinute, st.wSecond, u8);
        fclose(fp);
    }
    free(u8);
}

/* ---------------------------- 书籍数据读写 ---------------------------- */
static int validBook(const Book *b)
{
    if (b->id <= 0) return 0;
    if (b->total < 0 || b->total > 100000) return 0;
    if (b->borrowed < 0 || b->borrowed > b->total) return 0;
    return 1;
}

static int writePreorder(Node *t, FILE *fp)
{
    if (!t) return 1;
    if (fwrite(&t->data, sizeof(Book), 1, fp) != 1) return 0;
    if (!writePreorder(t->lc, fp)) return 0;
    return writePreorder(t->rc, fp);
}

int storageSave(Node *root)
{
    FILE *fp;
    int n = bstCount(root), ln = loanCount(), i;
    int ok = 1;

    fp = _wfopen(TMP_FILE, L"wb");
    if (!fp) return -1;

    {
        int magic = FILE_MAGIC, ver = FILE_VER;
        fwrite(&magic, sizeof(int), 1, fp);
        fwrite(&ver,   sizeof(int), 1, fp);
        fwrite(&n,     sizeof(int), 1, fp);
    }

    if (n > 0 && !writePreorder(root, fp))
        ok = 0;

    fwrite(&ln, sizeof(int), 1, fp);
    for (i = 0; i < ln; i++)
        if (fwrite(loanAt(i), sizeof(Loan), 1, fp) != 1) { ok = 0; break; }

    if (fflush(fp) != 0) ok = 0;
    fclose(fp);
    if (!ok) {
        DeleteFileW(TMP_FILE);
        return -1;
    }

    /* 原子替换：先写临时文件，成功后再覆盖正式文件 */
    if (!MoveFileExW(TMP_FILE, DATA_FILE, MOVEFILE_REPLACE_EXISTING)) {
        DeleteFileW(TMP_FILE);
        return -1;
    }
    return 0;
}

int storageLoad(Node **root)
{
    FILE *fp = _wfopen(DATA_FILE, L"rb");
    int first = 0, ver = 0, n = 0, i, loaded = 0, ok = 0;
    Book b;
    int bad = 0;

    loanReset();
    if (!fp) return 0;                      /* 首次运行：没有数据文件，正常 */

    if (fread(&first, sizeof(int), 1, fp) != 1) {
        fclose(fp);
        DeleteFileW(BAK_FILE);
        MoveFileW(DATA_FILE, BAK_FILE);
        return -1;
    }

    if (first == FILE_MAGIC) {              /* 新格式 */
        if (fread(&ver, sizeof(int), 1, fp) != 1 || ver != FILE_VER) {
            fclose(fp);
            DeleteFileW(BAK_FILE);
            MoveFileW(DATA_FILE, BAK_FILE);
            return -1;
        }
        if (fread(&n, sizeof(int), 1, fp) != 1) n = 0;
    } else {                                 /* 兼容旧版本：第一个 int 就是条数 */
        n = first;
    }

    if (n < 0 || n > 100000) {
        fclose(fp);
        DeleteFileW(BAK_FILE);
        MoveFileW(DATA_FILE, BAK_FILE);
        return -1;
    }

    for (i = 0; i < n; i++) {
        if (fread(&b, sizeof(Book), 1, fp) != 1) { bad = 1; break; }
        if (!validBook(&b)) { bad = 1; continue; }   /* 坏记录跳过 */
        b.name[NAME_LEN - 1]     = L'\0';
        b.author[AUTHOR_LEN - 1] = L'\0';
        *root = bstInsert(*root, b, &ok);
        if (ok) loaded++;
    }

    /* 新格式还有借阅记录 */
    if (first == FILE_MAGIC) {
        int ln = 0;
        if (fread(&ln, sizeof(int), 1, fp) == 1 && ln >= 0 && ln <= 200000) {
            for (i = 0; i < ln; i++) {
                Loan l;
                if (fread(&l, sizeof(Loan), 1, fp) != 1) break;
                if (l.bookId <= 0) continue;
                l.reader[31] = L'\0';
                l.borrowDate[15] = L'\0';
                l.dueDate[15] = L'\0';
                loanAdd(&l);
            }
        }
    }

    fclose(fp);

    if (bad) {                               /* 有坏数据，留一份备份便于排查 */
        DeleteFileW(BAK_FILE);
        CopyFileW(DATA_FILE, BAK_FILE, FALSE);
        return -2;
    }
    return loaded;
}

/* ------------------------------ TXT 导入导出 ------------------------------ */
int storageExportTxt(Node *root, const wchar_t *path, int *count)
{
    FILE *fp = _wfopen(path, L"wb");
    int n = 0;

    if (!fp) return -1;
    fprintf(fp, "# 编号\t书名\t作者\t总数\t已借出\n");
    {
        /* 中序输出保证按编号有序：用显式栈遍历 */
        int total = bstCount(root);
        Node **stack = NULL;
        int top = 0, cap = total + 8;
        Node *cur = root;
        char *u8;

        if (cap < 8) cap = 8;
        stack = (Node **)malloc(sizeof(Node *) * (size_t)cap);
        if (!stack) { fclose(fp); return -1; }

        while (cur || top > 0) {
            while (cur) { stack[top++] = cur; cur = cur->lc; }
            cur = stack[--top];
            {
                char name[256] = {0}, author[256] = {0};
                u8 = toUtf8(cur->data.name);
                if (u8) { strncpy(name, u8, 255); free(u8); }
                u8 = toUtf8(cur->data.author);
                if (u8) { strncpy(author, u8, 255); free(u8); }
                fprintf(fp, "%d\t%s\t%s\t%d\t%d\n",
                        cur->data.id, name, author,
                        cur->data.total, cur->data.borrowed);
                n++;
            }
            cur = cur->rc;
        }
        free(stack);
    }
    fclose(fp);
    if (count) *count = n;
    return 0;
}

/* 简单解析：每行 "编号 书名 作者 总数"，Tab 或空格分隔，编号/总量必须合法 */
int storageImportTxt(Node **root, const wchar_t *path, int *added)
{
    FILE *fp = _wfopen(path, L"rb");
    char line[512];
    int cnt = 0, ok;

    if (!fp) return -1;

    while (fgets(line, sizeof(line), fp)) {
        wchar_t wline[512];
        wchar_t *p, *next;
        Book b;
        int id, total;

        if (line[0] == '#' || line[0] == '\n' || line[0] == '\r') continue;
        if (MultiByteToWideChar(CP_UTF8, 0, line, -1, wline, 512) <= 0) continue;

        p = wline;
        while (*p == L' ' || *p == L'\t') p++;
        if (*p == L'\0' || *p == L'\r' || *p == L'\n') continue;

        id = (int)wcstol(p, &next, 10);
        if (next == p) continue;
        p = next;
        while (*p == L' ' || *p == L'\t') p++;

        /* 书名 */
        {
            wchar_t *start = p;
            while (*p && *p != L'\t' && *p != L'\r' && *p != L'\n') p++;
            if (p == start) continue;
            {
                int len = (int)(p - start);
                if (len > NAME_LEN - 1) len = NAME_LEN - 1;
                wcsncpy(b.name, start, (size_t)len);
                b.name[len] = L'\0';
            }
        }
        while (*p == L'\t' || *p == L' ') p++;

        /* 作者 */
        {
            wchar_t *start = p;
            while (*p && *p != L'\t' && *p != L'\r' && *p != L'\n') p++;
            {
                int len = (int)(p - start);
                if (len > AUTHOR_LEN - 1) len = AUTHOR_LEN - 1;
                if (len < 0) len = 0;
                wcsncpy(b.author, start, (size_t)len);
                b.author[len] = L'\0';
            }
        }
        while (*p == L'\t' || *p == L' ') p++;

        total = (int)wcstol(p, &next, 10);
        if (total <= 0) total = 1;

        b.id       = id;
        b.total    = total;
        b.borrowed = 0;
        if (b.id <= 0) continue;

        *root = bstInsert(*root, b, &ok);
        if (ok) cnt++;
    }
    fclose(fp);
    if (added) *added = cnt;
    return 0;
}
