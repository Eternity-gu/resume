/* ==========================================================================
 *  书籍借阅管理系统 —— Win32 增强版 v2
 *
 *  本文件（gui.c）只负责界面与交互，业务逻辑拆到：
 *      bst.c/h       二叉搜索树 BST / AVL：插入、查找、删除、旋转、统计
 *      storage.c/h   books.dat 原子读写、借阅记录、TXT 导入导出、操作日志
 *
 *  功能清单：
 *    · 列表 / 树形 / 借阅记录 三种视图
 *    · 实时搜索（编号、书名、作者模糊匹配）+ 多字段排序
 *    · 树形视图鼠标悬停高亮、点击联动表单、可显示高度/平衡因子
 *    · 添加 / 借阅 / 归还 / 删除 / 修改（独立编辑窗口）/ 撤销
 *    · TXT 导入导出、演示数据、统计面板
 *    · 状态栏操作反馈、操作日志 log.txt、数据原子保存
 *    · 单实例运行、窗口自适应、GDI 资源成对释放
 *
 *  编译：见 build.bat
 * ========================================================================== */

#ifndef UNICODE
#define UNICODE
#endif
#ifndef _UNICODE
#define _UNICODE
#endif
#define WIN32_LEAN_AND_MEAN

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <wchar.h>
#include <wctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bst.h"
#include "storage.h"

#ifndef USE_AVL
#define USE_AVL 1
#endif

/* ------------------------------ 控件 ID ------------------------------ */
#define IDC_BTN_VLIST   100
#define IDC_BTN_VTREE   101
#define IDC_BTN_VLOAN   102
#define IDC_SEARCH      103
#define IDC_SORT        104
#define IDC_LIST        105
#define IDC_LOANLIST    106
#define IDC_LBL_SEARCH  107

#define IDC_LBL_ID      110
#define IDC_EDIT_ID     111
#define IDC_LBL_NAME    112
#define IDC_EDIT_NAME   113
#define IDC_LBL_AUTHOR  114
#define IDC_EDIT_AUTHOR 115
#define IDC_LBL_TOTAL   116
#define IDC_EDIT_TOTAL  117
#define IDC_LBL_READER  118
#define IDC_EDIT_READER 119

#define IDC_BTN_ADD     130
#define IDC_BTN_BORROW  131
#define IDC_BTN_RETURN  132
#define IDC_BTN_DELETE  133
#define IDC_BTN_MODIFY  134
#define IDC_BTN_CLEAR   135
#define IDC_BTN_DEMO    136
#define IDC_BTN_SAVE    137
#define IDC_BTN_IMPORT  138
#define IDC_BTN_EXPORT  139
#define IDC_BTN_UNDO    140
#define IDC_BTN_STATS   141
#define IDC_STATUS      142

#define IDM_DEMO        2001
#define IDM_SAVE        2002
#define IDM_EXIT        2003
#define IDM_ABOUT       2004
#define IDM_VIEW_LIST   2005
#define IDM_VIEW_TREE   2006
#define IDM_VIEW_LOAN   2007
#define IDM_SHOW_BF     2008
#define IDM_STATS       2009
#define IDM_IMPORT      2010
#define IDM_EXPORT      2011
#define IDM_UNDO        2012

/* 编辑子窗口 */
#define IDC_E_ID        3001
#define IDC_E_NAME      3002
#define IDC_E_AUTHOR    3003
#define IDC_E_TOTAL     3004
#define IDC_E_OK        3010
#define IDC_E_CANCEL    3011

#define WM_EDIT_DONE    (WM_APP + 1)

/* ------------------------------ 状态 ------------------------------ */
enum { VWLIST = 0, VWTREE = 1, VWLOAN = 2 };
enum { SORT_ID = 0, SORT_NAME, SORT_AUTHOR, SORT_TOTAL };

#define UNDO_MAX 5

typedef struct {
    Book *books;
    int   nb;
    Loan *loans;
    int   nl;
} Snap;

static HWND   g_hwnd = NULL, g_hList = NULL, g_hLoan = NULL, g_hStatus = NULL;
static HWND   g_hSearch = NULL, g_hSort = NULL;
static HWND   g_hVList = NULL, g_hVTree = NULL, g_hVLoan = NULL;
static HFONT  g_hFont = NULL, g_hFontB = NULL, g_hFontS = NULL;
static HBRUSH g_hBg = NULL;
static Node  *g_root = NULL;

static int    g_view = VWLIST;
static int    g_sort = SORT_ID;
static int    g_showBF = 0;
static wchar_t g_query[128] = L"";

static Snap   g_undo[UNDO_MAX];
static int    g_undoCount = 0;
static int    g_undoPos = 0;

/* 树形视图布局缓存（用于绘制与鼠标命中） */
typedef struct { Node *node; int x, y; } TPos;
static TPos  *g_tp = NULL;
static int    g_tn = 0;
static int    g_tradius = 18;
static int    g_hover = -1;
static RECT   g_tArea;

/* 编辑窗口 */
static HWND   g_hEditDlg = NULL;
static int    g_editDone = 0, g_editOK = 0;
static Book   g_editBook;

/* ------------------------------ 小工具 ------------------------------ */
static void copyW(wchar_t *dst, size_t n, const wchar_t *src)
{
    wcsncpy(dst, src, n - 1);
    dst[n - 1] = L'\0';
}

static void infoBox(const wchar_t *text, UINT icon)
{
    MessageBoxW(g_hwnd, text, L"书籍借阅管理系统", MB_OK | icon);
}

static COLORREF shade(COLORREF c, int d)
{
    int r = GetRValue(c) + d, g = GetGValue(c) + d, b = GetBValue(c) + d;
    if (r < 0) r = 0;
    if (r > 255) r = 255;
    if (g < 0) g = 0;
    if (g > 255) g = 255;
    if (b < 0) b = 0;
    if (b > 255) b = 255;
    return RGB(r, g, b);
}

static void dateStr(wchar_t *buf, int n, int addDays)
{
    SYSTEMTIME st;
    FILETIME ft;
    ULARGE_INTEGER u;

    GetLocalTime(&st);
    SystemTimeToFileTime(&st, &ft);
    u.LowPart  = ft.dwLowDateTime;
    u.HighPart = ft.dwHighDateTime;
    u.QuadPart += (ULONGLONG)addDays * 864000000000ULL;
    ft.dwLowDateTime  = u.LowPart;
    ft.dwHighDateTime = u.HighPart;
    FileTimeToSystemTime(&ft, &st);
    swprintf(buf, (size_t)n, L"%04d-%02d-%02d", st.wYear, st.wMonth, st.wDay);
}

static int containsNoCase(const wchar_t *hay, const wchar_t *needle)
{
    size_t hl, nl, i, j;

    if (!needle || !*needle) return 1;
    hl = wcslen(hay);
    nl = wcslen(needle);
    if (nl > hl) return 0;

    for (i = 0; i + nl <= hl; i++) {
        for (j = 0; j < nl; j++) {
            if (towlower(hay[i + j]) != towlower(needle[j])) break;
        }
        if (j == nl) return 1;
    }
    return 0;
}

static int matchBook(const Book *b, const wchar_t *q)
{
    wchar_t idbuf[24];

    if (!q || !*q) return 1;
    swprintf(idbuf, 24, L"%d", b->id);
    return containsNoCase(idbuf, q) ||
           containsNoCase(b->name, q) ||
           containsNoCase(b->author, q);
}

/* ------------------------------ 撤销 ------------------------------ */
typedef struct { Book *arr; int n; } BookArr;

static void collectOne(Book *b, void *ctx)
{
    BookArr *ba = (BookArr *)ctx;
    ba->arr[ba->n++] = *b;
}

static BookArr collectBooks(void)
{
    BookArr ba;
    ba.n   = bstCount(g_root);
    ba.arr = ba.n > 0 ? (Book *)malloc(sizeof(Book) * (size_t)ba.n) : NULL;
    ba.n   = 0;
    if (ba.arr) bstInOrder(g_root, collectOne, &ba);
    return ba;
}

static void rebuildTree(Book *arr, int n)
{
    int i, ok;
    bstFree(g_root);
    g_root = NULL;
    for (i = 0; i < n; i++)
        g_root = bstInsert(g_root, arr[i], &ok);
}

static void pushUndo(void)
{
    BookArr ba = collectBooks();
    int nl = 0;
    Loan *ls = loanSnapshot(&nl);
    Snap *s = &g_undo[g_undoPos];

    free(s->books);
    free(s->loans);
    s->books = ba.arr;
    s->nb    = ba.n;
    s->loans = ls;
    s->nl    = nl;

    g_undoPos = (g_undoPos + 1) % UNDO_MAX;
    if (g_undoCount < UNDO_MAX) g_undoCount++;
}

/* 返回 1 表示撤销成功 */
static int doUndo(void)
{
    Snap *s;
    if (g_undoCount == 0) return 0;
    g_undoPos = (g_undoPos - 1 + UNDO_MAX) % UNDO_MAX;
    s = &g_undo[g_undoPos];

    rebuildTree(s->books, s->nb);

    {
        int n = s->nl, i;
        Loan *copy = n > 0 ? (Loan *)malloc(sizeof(Loan) * (size_t)n) : NULL;
        if (copy) memcpy(copy, s->loans, sizeof(Loan) * (size_t)n);
        loanRestore(copy, n);
        (void)i;
    }
    g_undoCount--;
    return 1;
}

/* ------------------------------ 状态栏 ------------------------------ */
static void setStatusMsg(const wchar_t *msg)
{
    if (g_hStatus) SendMessageW(g_hStatus, SB_SETTEXTW, 0, (LPARAM)msg);
}

static void updateStatusBar(void)
{
    wchar_t s[128];
    int parts[6];
    RECT rc;
    int n, total, borrowed, h;

    if (!g_hStatus) return;
    GetClientRect(g_hwnd, &rc);
    parts[0] = rc.right * 38 / 100;
    parts[1] = rc.right * 53 / 100;
    parts[2] = rc.right * 66 / 100;
    parts[3] = rc.right * 78 / 100;
    parts[4] = rc.right * 88 / 100;
    parts[5] = -1;
    SendMessageW(g_hStatus, SB_SETPARTS, 6, (LPARAM)parts);

    n        = bstCount(g_root);
    total    = bstSumTotal(g_root);
    borrowed = bstCountBorrowed(g_root);
    h        = bstHeight(g_root);

    swprintf(s, 128, L"种类：%d", n);
    SendMessageW(g_hStatus, SB_SETTEXTW, 1, (LPARAM)s);
    swprintf(s, 128, L"馆藏：%d 册", total);
    SendMessageW(g_hStatus, SB_SETTEXTW, 2, (LPARAM)s);
    swprintf(s, 128, L"已借出：%d 册", borrowed);
    SendMessageW(g_hStatus, SB_SETTEXTW, 3, (LPARAM)s);
    swprintf(s, 128, L"在借记录：%d", loanActiveCount());
    SendMessageW(g_hStatus, SB_SETTEXTW, 4, (LPARAM)s);
    swprintf(s, 128, L"树高：%d  %s", h, USE_AVL ? L"AVL" : L"BST");
    SendMessageW(g_hStatus, SB_SETTEXTW, 5, (LPARAM)s);
}

/* ------------------------------ 列表刷新 ------------------------------ */
static int g_sortKey = SORT_ID;

static int cmpBook(const void *a, const void *b)
{
    const Book *x = (const Book *)a;
    const Book *y = (const Book *)b;
    int r;

    switch (g_sortKey) {
    case SORT_NAME:
        r = wcscmp(x->name, y->name);
        return r ? r : (x->id - y->id);
    case SORT_AUTHOR:
        r = wcscmp(x->author, y->author);
        return r ? r : (x->id - y->id);
    case SORT_TOTAL:
        return (y->total - x->total) ? (y->total - x->total) : (x->id - y->id);
    default:
        return x->id - y->id;
    }
}

static void listRefresh(void)
{
    BookArr ba = collectBooks();
    Book *shown = NULL;
    int i, sn = 0;

    if (ba.n > 0) {
        shown = (Book *)malloc(sizeof(Book) * (size_t)ba.n);
        if (shown) {
            for (i = 0; i < ba.n; i++)
                if (matchBook(&ba.arr[i], g_query)) shown[sn++] = ba.arr[i];
            g_sortKey = g_sort;
            if (sn > 1) qsort(shown, (size_t)sn, sizeof(Book), cmpBook);
        }
    }

    ListView_DeleteAllItems(g_hList);
    for (i = 0; i < sn; i++) {
        LVITEMW it;
        wchar_t buf[32];

        ZeroMemory(&it, sizeof(it));
        it.mask    = LVIF_TEXT;
        it.iItem   = i;
        it.iSubItem = 0;
        swprintf(buf, 32, L"%d", shown[i].id);
        it.pszText = buf;
        ListView_InsertItem(g_hList, &it);

        ListView_SetItemText(g_hList, i, 1, shown[i].name);
        ListView_SetItemText(g_hList, i, 2, shown[i].author);
        swprintf(buf, 32, L"%d", shown[i].total);
        ListView_SetItemText(g_hList, i, 3, buf);
        swprintf(buf, 32, L"%d", shown[i].borrowed);
        ListView_SetItemText(g_hList, i, 4, buf);
        swprintf(buf, 32, L"%d", shown[i].total - shown[i].borrowed);
        ListView_SetItemText(g_hList, i, 5, buf);
    }

    if (sn == 0 && (g_query[0] || ba.n == 0)) {
        wchar_t m[160];
        if (g_query[0])
            swprintf(m, 160, L"未找到与“%s”匹配的书籍", g_query);
        else
            wcscpy(m, L"暂无书籍，可“载入演示数据”或添加书籍");
        setStatusMsg(m);
    } else if (g_query[0]) {
        wchar_t m[160];
        swprintf(m, 160, L"搜索“%s”：匹配 %d 条", g_query, sn);
        setStatusMsg(m);
    }

    free(ba.arr);
    free(shown);
}

static void loanListRefresh(void)
{
    int i, n = loanCount();
    ListView_DeleteAllItems(g_hLoan);

    for (i = n - 1; i >= 0; i--) {
        Loan *l = loanAt(i);
        LVITEMW it;
        wchar_t buf[32];
        Node *b;
        int row = n - 1 - i;

        ZeroMemory(&it, sizeof(it));
        it.mask     = LVIF_TEXT;
        it.iItem    = row;
        it.iSubItem = 0;
        swprintf(buf, 32, L"%d", l->id);
        it.pszText  = buf;
        ListView_InsertItem(g_hLoan, &it);

        swprintf(buf, 32, L"%d", l->bookId);
        ListView_SetItemText(g_hLoan, row, 1, buf);

        b = bstSearchEx(g_root, l->bookId, NULL);
        ListView_SetItemText(g_hLoan, row, 2, b ? b->data.name : L"（已删除）");
        ListView_SetItemText(g_hLoan, row, 3, l->reader);
        ListView_SetItemText(g_hLoan, row, 4, l->borrowDate);
        ListView_SetItemText(g_hLoan, row, 5, l->dueDate);
        ListView_SetItemText(g_hLoan, row, 6, l->returned ? L"已归还" : L"在借");
    }
}

static void refreshAll(void)
{
    listRefresh();
    loanListRefresh();
    updateStatusBar();
    if (g_view == VWTREE) InvalidateRect(g_hwnd, NULL, TRUE);
}

/* ------------------------------ 树形布局 ------------------------------ */
static void freeTreeLayout(void)
{
    free(g_tp);
    g_tp   = NULL;
    g_tn   = 0;
    g_hover = -1;
}

static void buildTreeLayout(RECT area)
{
    int n = bstCount(g_root);
    int hgt = bstHeight(g_root);
    int i, idx = 0, sp = 0;
    Node **stack;
    int left, right, top, bottom, w, h;
    double sx, sy;
    int radius;

    free(g_tp);
    g_tp = NULL;
    g_tn = 0;
    g_hover = -1;
    g_tArea = area;
    if (n <= 0) return;

    g_tp  = (TPos *)malloc(sizeof(TPos) * (size_t)n);
    stack = (Node **)malloc(sizeof(Node *) * (size_t)n);
    if (!g_tp || !stack) {
        free(g_tp);
        g_tp = NULL;
        free(stack);
        return;
    }

    /* 1) 中序遍历：确定每个结点的横向次序 */
    {
        Node *cur = g_root;
        while (cur || sp > 0) {
            while (cur) { stack[sp++] = cur; cur = cur->lc; }
            cur = stack[--sp];
            g_tp[idx].node = cur;
            g_tp[idx].x    = idx;
            g_tp[idx].y    = 0;
            idx++;
            cur = cur->rc;
        }
    }

    /* 2) 先序遍历：确定每个结点的纵向层次（深度） */
    {
        Node **sn = (Node **)malloc(sizeof(Node *) * (size_t)n);
        int *sd = (int *)malloc(sizeof(int) * (size_t)n);
        if (sn && sd) {
            int s2 = 0, k;
            sn[s2] = g_root;
            sd[s2] = 0;
            s2++;
            while (s2 > 0) {
                Node *nd;
                int d;
                s2--;
                nd = sn[s2];
                d  = sd[s2];
                for (k = 0; k < n; k++) {
                    if (g_tp[k].node == nd) { g_tp[k].y = d; break; }
                }
                if (nd->lc) { sn[s2] = nd->lc; sd[s2] = d + 1; s2++; }
                if (nd->rc) { sn[s2] = nd->rc; sd[s2] = d + 1; s2++; }
            }
        }
        free(sn);
        free(sd);
    }

    left   = area.left + 40;
    right  = area.right - 40;
    top    = area.top + 78;
    bottom = area.bottom - 26;
    w = right - left;
    h = bottom - top;
    if (w < 120) w = 120;
    if (h < 80)  h = 80;

    sx = (n > 1) ? (double)w / (double)(n - 1) : 0.0;
    sy = (hgt > 1) ? (double)h / (double)(hgt - 1) : 0.0;

    radius = 20;
    if (sx > 0 && sx * 0.40 < radius) radius = (int)(sx * 0.40);
    if (sy > 0 && sy * 0.34 < radius) radius = (int)(sy * 0.34);
    if (radius < 8)  radius = 8;
    if (radius > 20) radius = 20;
    g_tradius = radius;

    for (i = 0; i < n; i++) {
        g_tp[i].x = left + (int)(sx * g_tp[i].x);
        g_tp[i].y = top  + (int)(sy * g_tp[i].y);
    }
    g_tn = n;

    free(stack);
}

/* ------------------------------ 树形绘制 ------------------------------ */
static void paintTree(HDC dc, RECT area)
{
    int i, j;
    wchar_t info[200];
    HPEN penEdge, penNode, penHi, oldPen;
    HBRUSH brNode, brHi, oldBrush;

    SetBkMode(dc, TRANSPARENT);
    SelectObject(dc, g_hFontS);

    buildTreeLayout(area);

    if (g_tn == 0) {
        RECT r = area;
        SetTextColor(dc, RGB(120, 130, 145));
        SelectObject(dc, g_hFont);
        DrawTextW(dc, L"暂无书籍数据，先“载入演示数据”或添加书籍。", -1, &r,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    penEdge = CreatePen(PS_SOLID, 2, RGB(150, 165, 185));
    oldPen  = (HPEN)SelectObject(dc, penEdge);

    for (i = 0; i < g_tn; i++) {
        Node *nd = g_tp[i].node;
        Node *kids[2];
        kids[0] = nd->lc;
        kids[1] = nd->rc;
        for (j = 0; j < 2; j++) {
            int k;
            if (!kids[j]) continue;
            for (k = 0; k < g_tn; k++) {
                if (g_tp[k].node == kids[j]) {
                    MoveToEx(dc, g_tp[i].x, g_tp[i].y + g_tradius, NULL);
                    LineTo(dc, g_tp[k].x, g_tp[k].y - g_tradius);
                    break;
                }
            }
        }
    }
    SelectObject(dc, oldPen);
    DeleteObject(penEdge);

    penNode = CreatePen(PS_SOLID, 2, RGB(21, 101, 192));
    penHi   = CreatePen(PS_SOLID, 3, RGB(239, 108, 0));
    brNode  = CreateSolidBrush(RGB(227, 242, 253));
    brHi    = CreateSolidBrush(RGB(255, 224, 178));

    oldPen   = (HPEN)SelectObject(dc, penNode);
    oldBrush = (HBRUSH)SelectObject(dc, brNode);

    for (i = 0; i < g_tn; i++) {
        wchar_t idbuf[24];
        RECT tr;
        int isHover = (i == g_hover);

        SelectObject(dc, isHover ? penHi : penNode);
        SelectObject(dc, isHover ? brHi : brNode);
        Ellipse(dc, g_tp[i].x - g_tradius, g_tp[i].y - g_tradius,
                    g_tp[i].x + g_tradius, g_tp[i].y + g_tradius);

        swprintf(idbuf, 24, L"%d", g_tp[i].node->data.id);
        SetRect(&tr, g_tp[i].x - g_tradius * 2, g_tp[i].y - g_tradius,
                     g_tp[i].x + g_tradius * 2, g_tp[i].y + g_tradius);
        SetTextColor(dc, isHover ? RGB(230, 81, 0) : RGB(13, 71, 161));
        DrawTextW(dc, idbuf, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (g_showBF && g_tradius >= 14) {
            int lh = g_tp[i].node->lc ? g_tp[i].node->lc->height : 0;
            int rh = g_tp[i].node->rc ? g_tp[i].node->rc->height : 0;
            wchar_t sub[32];
            RECT sr;
            swprintf(sub, 32, L"h%d b%+d", g_tp[i].node->height, lh - rh);
            SetRect(&sr, g_tp[i].x - 40, g_tp[i].y + g_tradius + 1,
                         g_tp[i].x + 40, g_tp[i].y + g_tradius + 17);
            SetTextColor(dc, RGB(120, 130, 145));
            DrawTextW(dc, sub, -1, &sr, DT_CENTER | DT_TOP | DT_SINGLELINE);
        }
    }

    SelectObject(dc, oldPen);
    SelectObject(dc, oldBrush);
    DeleteObject(penNode);
    DeleteObject(penHi);
    DeleteObject(brNode);
    DeleteObject(brHi);

    SelectObject(dc, g_hFont);
    swprintf(info, 200,
             L"结点数：%d      树高：%d      累计旋转：%ld      悬停结点可查看/回填",
             g_tn, bstHeight(g_root), bstTotalRotations());
    SetTextColor(dc, RGB(90, 100, 115));
    {
        RECT ir;
        SetRect(&ir, area.left + 16, area.top + 12, area.right - 16, area.top + 38);
        DrawTextW(dc, info, -1, &ir, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

/* ------------------------------ 自绘按钮 ------------------------------ */
static COLORREF buttonColor(int id)
{
    switch (id) {
    case IDC_BTN_ADD:    return RGB(46, 125, 50);
    case IDC_BTN_BORROW: return RGB(21, 101, 192);
    case IDC_BTN_RETURN: return RGB(0, 131, 143);
    case IDC_BTN_DELETE: return RGB(198, 40, 40);
    case IDC_BTN_MODIFY: return RGB(106, 27, 154);
    case IDC_BTN_CLEAR:  return RGB(84, 110, 122);
    case IDC_BTN_DEMO:   return RGB(239, 108, 0);
    case IDC_BTN_SAVE:   return RGB(55, 71, 79);
    case IDC_BTN_IMPORT: return RGB(96, 125, 139);
    case IDC_BTN_EXPORT: return RGB(69, 90, 100);
    case IDC_BTN_UNDO:   return RGB(120, 86, 0);
    case IDC_BTN_STATS:  return RGB(38, 50, 56);
    default:             return RGB(120, 130, 145);
    }
}

static void drawOwnerButton(LPDRAWITEMSTRUCT d)
{
    wchar_t text[64];
    int id = GetDlgCtrlID(d->hwndItem);
    COLORREF base;
    int pressed = (d->itemState & ODS_SELECTED) != 0;
    HBRUSH br, oldBr;
    HPEN pen, oldPen;
    RECT r = d->rcItem, tr;

    GetWindowTextW(d->hwndItem, text, 64);

    if (id == IDC_BTN_VLIST || id == IDC_BTN_VTREE || id == IDC_BTN_VLOAN) {
        int active = (id == IDC_BTN_VLIST && g_view == VWLIST) ||
                     (id == IDC_BTN_VTREE && g_view == VWTREE) ||
                     (id == IDC_BTN_VLOAN && g_view == VWLOAN);
        base = active ? RGB(21, 101, 192) : RGB(236, 239, 243);
        br   = CreateSolidBrush(pressed ? shade(base, -18) : base);
        pen  = CreatePen(PS_SOLID, 1, active ? RGB(13, 71, 161) : RGB(200, 206, 214));
        oldBr  = (HBRUSH)SelectObject(d->hDC, br);
        oldPen = (HPEN)SelectObject(d->hDC, pen);
        RoundRect(d->hDC, r.left, r.top, r.right, r.bottom, 8, 8);
        SelectObject(d->hDC, oldBr);
        SelectObject(d->hDC, oldPen);
        DeleteObject(br);
        DeleteObject(pen);

        SetBkMode(d->hDC, TRANSPARENT);
        SetTextColor(d->hDC, active ? RGB(255, 255, 255) : RGB(55, 71, 79));
        SelectObject(d->hDC, g_hFontB);
        tr = r;
        DrawTextW(d->hDC, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        return;
    }

    base = buttonColor(id);
    br   = CreateSolidBrush(pressed ? shade(base, 28) : base);
    pen  = CreatePen(PS_SOLID, 1, shade(base, -40));
    oldBr  = (HBRUSH)SelectObject(d->hDC, br);
    oldPen = (HPEN)SelectObject(d->hDC, pen);
    RoundRect(d->hDC, r.left, r.top, r.right, r.bottom, 10, 10);
    SelectObject(d->hDC, oldBr);
    SelectObject(d->hDC, oldPen);
    DeleteObject(br);
    DeleteObject(pen);

    tr = r;
    if (pressed) OffsetRect(&tr, 0, 1);
    SetBkMode(d->hDC, TRANSPARENT);
    SetTextColor(d->hDC, RGB(255, 255, 255));
    SelectObject(d->hDC, g_hFontB);
    DrawTextW(d->hDC, text, -1, &tr, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
}

/* ------------------------------ 布局 ------------------------------ */
static void doLayout(HWND h)
{
    RECT rc, sr;
    int cx, cy, pad = 14, panel = 300, listW, x, y, half, contentTop;

    SendMessageW(g_hStatus, WM_SIZE, 0, 0);
    GetClientRect(h, &rc);
    /* 最小化时客户区为 0，若继续布局会把控件推到屏幕外；直接跳过，恢复时再重排 */
    if (rc.right < 260 || rc.bottom < 240) return;
    GetWindowRect(g_hStatus, &sr);
    cy = rc.bottom - (sr.bottom - sr.top);
    cx = rc.right;

    MoveWindow(g_hVList, pad,        pad, 94, 30, TRUE);
    MoveWindow(g_hVTree, pad + 100,  pad, 94, 30, TRUE);
    MoveWindow(g_hVLoan, pad + 200,  pad, 94, 30, TRUE);
    MoveWindow(g_hSearch, pad + 340, pad + 3, 262, 25, TRUE);
    MoveWindow(GetDlgItem(h, IDC_LBL_SEARCH), pad + 302, pad + 7, 36, 20, TRUE);
    MoveWindow(g_hSort,  pad + 616,  pad + 2, 168, 25, TRUE);

    contentTop = pad + 44;
    listW = cx - panel - pad * 3;
    if (listW < 300) listW = 300;
    if (cx - pad * 3 - panel < 300) listW = cx - pad * 3 - panel;

    MoveWindow(g_hList, pad, contentTop, listW, cy - contentTop - pad, TRUE);
    MoveWindow(g_hLoan, pad, contentTop, listW, cy - contentTop - pad, TRUE);

    {
        int fixedW = 70 + 58 + 58 + 58;
        int rest   = listW - fixedW - 6;
        if (rest < 120) rest = 120;
        ListView_SetColumnWidth(g_hList, 0, 70);
        ListView_SetColumnWidth(g_hList, 1, (int)(rest * 0.56));
        ListView_SetColumnWidth(g_hList, 2, (int)(rest * 0.44));
        ListView_SetColumnWidth(g_hList, 3, 58);
        ListView_SetColumnWidth(g_hList, 4, 58);
        ListView_SetColumnWidth(g_hList, 5, 58);

        ListView_SetColumnWidth(g_hLoan, 0, 60);
        ListView_SetColumnWidth(g_hLoan, 1, 66);
        ListView_SetColumnWidth(g_hLoan, 2, (int)(rest * 0.42));
        ListView_SetColumnWidth(g_hLoan, 3, (int)(rest * 0.28));
        ListView_SetColumnWidth(g_hLoan, 4, 96);
        ListView_SetColumnWidth(g_hLoan, 5, 96);
        ListView_SetColumnWidth(g_hLoan, 6, 70);
    }

    x = pad + listW + pad;
    half = (panel - 8) / 2;
    y = contentTop;

    MoveWindow(GetDlgItem(h, IDC_LBL_ID),      x, y + 6, 52, 20, TRUE);
    MoveWindow(GetDlgItem(h, IDC_EDIT_ID),     x + 54, y, panel - 54, 26, TRUE);
    y += 32;
    MoveWindow(GetDlgItem(h, IDC_LBL_NAME),    x, y + 6, 52, 20, TRUE);
    MoveWindow(GetDlgItem(h, IDC_EDIT_NAME),   x + 54, y, panel - 54, 26, TRUE);
    y += 32;
    MoveWindow(GetDlgItem(h, IDC_LBL_AUTHOR),  x, y + 6, 52, 20, TRUE);
    MoveWindow(GetDlgItem(h, IDC_EDIT_AUTHOR), x + 54, y, panel - 54, 26, TRUE);
    y += 32;
    MoveWindow(GetDlgItem(h, IDC_LBL_TOTAL),   x, y + 6, 52, 20, TRUE);
    MoveWindow(GetDlgItem(h, IDC_EDIT_TOTAL),  x + 54, y, panel - 54, 26, TRUE);
    y += 32;
    MoveWindow(GetDlgItem(h, IDC_LBL_READER),  x, y + 6, 52, 20, TRUE);
    MoveWindow(GetDlgItem(h, IDC_EDIT_READER), x + 54, y, panel - 54, 26, TRUE);
    y += 40;

    MoveWindow(GetDlgItem(h, IDC_BTN_ADD),     x, y, panel, 34, TRUE); y += 38;
    MoveWindow(GetDlgItem(h, IDC_BTN_BORROW),  x, y, half, 32, TRUE);
    MoveWindow(GetDlgItem(h, IDC_BTN_RETURN),  x + half + 8, y, half, 32, TRUE); y += 36;
    MoveWindow(GetDlgItem(h, IDC_BTN_DELETE),  x, y, half, 32, TRUE);
    MoveWindow(GetDlgItem(h, IDC_BTN_MODIFY),  x + half + 8, y, half, 32, TRUE); y += 36;
    MoveWindow(GetDlgItem(h, IDC_BTN_IMPORT),  x, y, half, 32, TRUE);
    MoveWindow(GetDlgItem(h, IDC_BTN_EXPORT),  x + half + 8, y, half, 32, TRUE); y += 36;
    MoveWindow(GetDlgItem(h, IDC_BTN_UNDO),    x, y, half, 32, TRUE);
    MoveWindow(GetDlgItem(h, IDC_BTN_STATS),   x + half + 8, y, half, 32, TRUE); y += 36;
    MoveWindow(GetDlgItem(h, IDC_BTN_DEMO),    x, y, half, 32, TRUE);
    MoveWindow(GetDlgItem(h, IDC_BTN_SAVE),    x + half + 8, y, half, 32, TRUE); y += 36;
    MoveWindow(GetDlgItem(h, IDC_BTN_CLEAR),   x, y, panel, 30, TRUE);

    updateStatusBar();
    InvalidateRect(h, NULL, TRUE);
    if (g_view == VWTREE) InvalidateRect(h, NULL, TRUE);
}

/* ------------------------------ 控件创建 ------------------------------ */
static HWND makeStatic(HWND h, const wchar_t *text, int id)
{
    HWND w = CreateWindowExW(0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT,
                             0, 0, 10, 10, h, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(w, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    return w;
}

static HWND makeEdit(HWND h, int id)
{
    HWND w = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                             0, 0, 10, 10, h, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(w, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    return w;
}

static HWND makeButton(HWND h, const wchar_t *text, int id)
{
    HWND w = CreateWindowExW(0, L"BUTTON", text,
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_OWNERDRAW,
                             0, 0, 10, 10, h, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(w, WM_SETFONT, (WPARAM)g_hFontB, TRUE);
    return w;
}

static void addColumn(HWND lv, int idx, const wchar_t *text, int width)
{
    LVCOLUMNW col;
    ZeroMemory(&col, sizeof(col));
    col.mask     = LVCF_TEXT | LVCF_WIDTH | LVCF_SUBITEM;
    col.iSubItem = idx;
    col.cx       = width;
    col.pszText  = (LPWSTR)text;
    ListView_InsertColumn(lv, idx, &col);
}

static void createLists(HWND h)
{
    g_hList = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                              WS_CHILD | WS_VISIBLE | LVS_REPORT |
                              LVS_SINGLESEL | LVS_SHOWSELALWAYS,
                              0, 0, 10, 10, h, (HMENU)IDC_LIST, NULL, NULL);
    SendMessageW(g_hList, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    ListView_SetExtendedListViewStyle(g_hList,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    addColumn(g_hList, 0, L"编号", 70);
    addColumn(g_hList, 1, L"书名", 220);
    addColumn(g_hList, 2, L"作者", 160);
    addColumn(g_hList, 3, L"总数", 58);
    addColumn(g_hList, 4, L"借出", 58);
    addColumn(g_hList, 5, L"可借", 58);

    g_hLoan = CreateWindowExW(WS_EX_CLIENTEDGE, WC_LISTVIEWW, L"",
                              WS_CHILD | LVS_REPORT | LVS_SINGLESEL,
                              0, 0, 10, 10, h, (HMENU)IDC_LOANLIST, NULL, NULL);
    SendMessageW(g_hLoan, WM_SETFONT, (WPARAM)g_hFont, TRUE);
    ListView_SetExtendedListViewStyle(g_hLoan,
        LVS_EX_FULLROWSELECT | LVS_EX_GRIDLINES | LVS_EX_DOUBLEBUFFER);
    addColumn(g_hLoan, 0, L"记录", 60);
    addColumn(g_hLoan, 1, L"编号", 66);
    addColumn(g_hLoan, 2, L"书名", 180);
    addColumn(g_hLoan, 3, L"借阅人", 100);
    addColumn(g_hLoan, 4, L"借出日期", 96);
    addColumn(g_hLoan, 5, L"应还日期", 96);
    addColumn(g_hLoan, 6, L"状态", 70);
}

/* ------------------------------ 视图切换 ------------------------------ */
static void setView(int v)
{
    g_view = v;
    ShowWindow(g_hList, v == VWLIST ? SW_SHOW : SW_HIDE);
    ShowWindow(g_hLoan, v == VWLOAN ? SW_SHOW : SW_HIDE);
    if (v != VWTREE) freeTreeLayout();
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_VLIST), NULL, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_VTREE), NULL, TRUE);
    InvalidateRect(GetDlgItem(g_hwnd, IDC_BTN_VLOAN), NULL, TRUE);
    InvalidateRect(g_hwnd, NULL, TRUE);
}

/* ------------------------------ 编辑子窗口 ------------------------------ */
static LRESULT CALLBACK EditProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        wchar_t buf[32];
        static const wchar_t *labels[] = { L"编号（只读）", L"书名", L"作者", L"馆藏总数" };
        int ids[4] = { IDC_E_ID, IDC_E_NAME, IDC_E_AUTHOR, IDC_E_TOTAL };
        int i;

        for (i = 0; i < 4; i++) {
            HWND lb = CreateWindowExW(0, L"STATIC", labels[i], WS_CHILD | WS_VISIBLE,
                                      18, 16 + i * 40 + 5, 90, 20, h, NULL, NULL, NULL);
            HWND ed = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                      112, 16 + i * 40, 240, 26, h,
                                      (HMENU)(INT_PTR)ids[i], NULL, NULL);
            SendMessageW(lb, WM_SETFONT, (WPARAM)g_hFont, TRUE);
            SendMessageW(ed, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        }
        swprintf(buf, 32, L"%d", g_editBook.id);
        SetDlgItemTextW(h, IDC_E_ID, buf);
        SetDlgItemTextW(h, IDC_E_NAME, g_editBook.name);
        SetDlgItemTextW(h, IDC_E_AUTHOR, g_editBook.author);
        swprintf(buf, 32, L"%d", g_editBook.total);
        SetDlgItemTextW(h, IDC_E_TOTAL, buf);
        EnableWindow(GetDlgItem(h, IDC_E_ID), FALSE);

        {
            HWND ok = CreateWindowExW(0, L"BUTTON", L"确定",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                                      150, 190, 92, 32, h, (HMENU)IDC_E_OK, NULL, NULL);
            HWND cc = CreateWindowExW(0, L"BUTTON", L"取消",
                                      WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                                      260, 190, 92, 32, h, (HMENU)IDC_E_CANCEL, NULL, NULL);
            SendMessageW(ok, WM_SETFONT, (WPARAM)g_hFont, TRUE);
            SendMessageW(cc, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        }
        SetFocus(GetDlgItem(h, IDC_E_NAME));
        return 0;
    }
    case WM_COMMAND:
        if (LOWORD(wp) == IDC_E_OK) {
            wchar_t name[NAME_LEN], author[AUTHOR_LEN], tot[32];
            int total;

            GetDlgItemTextW(h, IDC_E_NAME, name, NAME_LEN);
            GetDlgItemTextW(h, IDC_E_AUTHOR, author, AUTHOR_LEN);
            GetDlgItemTextW(h, IDC_E_TOTAL, tot, 32);
            total = _wtoi(tot);

            if (!name[0]) {
                MessageBoxW(h, L"书名不能为空。", L"输入校验", MB_OK | MB_ICONWARNING);
                SetFocus(GetDlgItem(h, IDC_E_NAME));
                return 0;
            }
            if (total < g_editBook.borrowed) {
                MessageBoxW(h, L"总数不能小于已借出的数量。", L"输入校验",
                            MB_OK | MB_ICONWARNING);
                return 0;
            }
            if (total <= 0) {
                MessageBoxW(h, L"总数必须大于 0。", L"输入校验", MB_OK | MB_ICONWARNING);
                return 0;
            }
            copyW(g_editBook.name, NAME_LEN, name);
            copyW(g_editBook.author, AUTHOR_LEN, author[0] ? author : L"未知");
            g_editBook.total = total;
            g_editOK = 1;
            DestroyWindow(h);
            return 0;
        }
        if (LOWORD(wp) == IDC_E_CANCEL) {
            g_editOK = 0;
            DestroyWindow(h);
            return 0;
        }
        break;
    case WM_CLOSE:
        g_editOK = 0;
        DestroyWindow(h);
        return 0;
    case WM_DESTROY:
        g_hEditDlg = NULL;
        g_editDone = 1;
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

static int runEditDialog(Book *b)
{
    HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(g_hwnd, GWLP_HINSTANCE);
    MSG msg;

    g_editBook = *b;
    g_editOK   = 0;
    g_editDone = 0;

    g_hEditDlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"BookEditWnd", L"修改书籍信息",
                                 WS_POPUP | WS_CAPTION | WS_SYSMENU | WS_VISIBLE,
                                 0, 0, 386, 272, g_hwnd, NULL, hInst, NULL);
    if (!g_hEditDlg) return 0;

    {
        RECT r, pr;
        GetWindowRect(g_hEditDlg, &r);
        GetWindowRect(g_hwnd, &pr);
        SetWindowPos(g_hEditDlg, NULL,
                     pr.left + (pr.right - pr.left - (r.right - r.left)) / 2,
                     pr.top + (pr.bottom - pr.top - (r.bottom - r.top)) / 2,
                     0, 0, SWP_NOSIZE | SWP_NOZORDER);
    }

    EnableWindow(g_hwnd, FALSE);

    while (!g_editDone) {
        BOOL got = GetMessageW(&msg, NULL, 0, 0);
        if (got == -1) break;
        if (got == 0) { PostQuitMessage((int)msg.wParam); break; }
        if (!IsDialogMessageW(g_hEditDlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(g_hwnd, TRUE);
    SetForegroundWindow(g_hwnd);
    return g_editOK;
}

/* ------------------------------ 业务操作 ------------------------------ */
static void clearInputs(void)
{
    SetDlgItemTextW(g_hwnd, IDC_EDIT_ID,     L"");
    SetDlgItemTextW(g_hwnd, IDC_EDIT_NAME,   L"");
    SetDlgItemTextW(g_hwnd, IDC_EDIT_AUTHOR, L"");
    SetDlgItemTextW(g_hwnd, IDC_EDIT_TOTAL,  L"");
    SetDlgItemTextW(g_hwnd, IDC_EDIT_READER, L"");
    SetFocus(GetDlgItem(g_hwnd, IDC_EDIT_ID));
}

static int readIntField(int id, int *out, const wchar_t *what)
{
    wchar_t buf[32];
    int v;
    GetDlgItemTextW(g_hwnd, id, buf, 32);
    if (!buf[0]) {
        wchar_t m[96];
        swprintf(m, 96, L"请填写%s。", what);
        setStatusMsg(m);
        infoBox(m, MB_ICONWARNING);
        return 0;
    }
    v = _wtoi(buf);
    {
        wchar_t *p = buf;
        while (*p == L' ') p++;
        if (*p == L'-' || v <= 0) {
            wchar_t m[96];
            swprintf(m, 96, L"%s必须是正整数。", what);
            setStatusMsg(m);
            infoBox(m, MB_ICONWARNING);
            return 0;
        }
    }
    *out = v;
    return 1;
}

static void onAdd(void)
{
    wchar_t name[NAME_LEN], author[AUTHOR_LEN];
    Book b;
    int id, total, ok = 0;

    if (!readIntField(IDC_EDIT_ID, &id, L"编号")) return;
    if (!readIntField(IDC_EDIT_TOTAL, &total, L"馆藏总数")) return;

    GetDlgItemTextW(g_hwnd, IDC_EDIT_NAME, name, NAME_LEN);
    GetDlgItemTextW(g_hwnd, IDC_EDIT_AUTHOR, author, AUTHOR_LEN);

    if (!name[0]) {
        setStatusMsg(L"添加失败：书名不能为空");
        infoBox(L"书名不能为空。", MB_ICONWARNING);
        return;
    }
    if (bstSearchEx(g_root, id, NULL)) {
        wchar_t m[96];
        swprintf(m, 96, L"编号 %d 已存在，不能重复添加。", id);
        setStatusMsg(m);
        infoBox(m, MB_ICONWARNING);
        return;
    }

    ZeroMemory(&b, sizeof(b));
    b.id       = id;
    copyW(b.name, NAME_LEN, name);
    copyW(b.author, AUTHOR_LEN, author[0] ? author : L"未知");
    b.total    = total;
    b.borrowed = 0;

    pushUndo();
    g_root = bstInsert(g_root, b, &ok);
    refreshAll();
    clearInputs();

    {
        wchar_t m[128];
        swprintf(m, 128, L"已添加：《%s》（编号 %d）", b.name, b.id);
        setStatusMsg(m);
        logWrite(L"添加书籍 编号=%d 书名=%s 总数=%d", b.id, b.name, b.total);
    }
}

static void onBorrow(void)
{
    wchar_t reader[32];
    int id;
    Node *p;
    Loan l;

    if (!readIntField(IDC_EDIT_ID, &id, L"借阅编号")) return;
    p = bstSearchEx(g_root, id, NULL);
    if (!p) {
        setStatusMsg(L"借阅失败：未找到该编号的书籍");
        infoBox(L"未找到该编号的书籍。", MB_ICONWARNING);
        return;
    }
    if (p->data.borrowed >= p->data.total) {
        wchar_t m[128];
        swprintf(m, 128, L"《%s》已全部借出，无可借库存。", p->data.name);
        setStatusMsg(m);
        infoBox(m, MB_ICONWARNING);
        return;
    }

    GetDlgItemTextW(g_hwnd, IDC_EDIT_READER, reader, 32);
    if (!reader[0]) {
        setStatusMsg(L"借阅失败：请填写借阅人");
        infoBox(L"请填写借阅人姓名（用于借阅记录）。", MB_ICONWARNING);
        SetFocus(GetDlgItem(g_hwnd, IDC_EDIT_READER));
        return;
    }

    ZeroMemory(&l, sizeof(l));
    l.bookId = id;
    copyW(l.reader, 32, reader);
    dateStr(l.borrowDate, 16, 0);
    dateStr(l.dueDate, 16, 30);
    l.returned = 0;

    pushUndo();
    loanAdd(&l);
    p->data.borrowed++;

    refreshAll();
    {
        wchar_t m[200];
        swprintf(m, 200, L"借阅成功：《%s》  借阅人 %s  应还 %s",
                 p->data.name, l.reader, l.dueDate);
        setStatusMsg(m);
        logWrite(L"借阅 编号=%d 书名=%s 借阅人=%s 应还=%s",
                 id, p->data.name, l.reader, l.dueDate);
    }
}

static void onReturn(void)
{
    int id;
    Node *p;
    Loan l;

    if (!readIntField(IDC_EDIT_ID, &id, L"归还编号")) return;
    p = bstSearchEx(g_root, id, NULL);
    if (!p) {
        setStatusMsg(L"归还失败：未找到该编号的书籍");
        infoBox(L"未找到该编号的书籍。", MB_ICONWARNING);
        return;
    }
    if (p->data.borrowed <= 0) {
        setStatusMsg(L"归还失败：该书没有借出记录");
        infoBox(L"该书没有借出记录，无需归还。", MB_ICONWARNING);
        return;
    }

    pushUndo();
    ZeroMemory(&l, sizeof(l));
    if (loanReturnByBook(id, &l))
        p->data.borrowed--;

    refreshAll();
    {
        wchar_t m[200];
        if (l.reader[0])
            swprintf(m, 200, L"归还成功：《%s》  借阅人 %s  剩余可借 %d",
                     p->data.name, l.reader, p->data.total - p->data.borrowed);
        else
            swprintf(m, 200, L"归还成功：《%s》  剩余可借 %d",
                     p->data.name, p->data.total - p->data.borrowed);
        setStatusMsg(m);
        logWrite(L"归还 编号=%d 书名=%s 借阅人=%s", id, p->data.name,
                 l.reader[0] ? l.reader : L"-");
    }
}

static void onDelete(void)
{
    int id;
    Node *p;
    int ok = 0;
    wchar_t msg[220];

    if (!readIntField(IDC_EDIT_ID, &id, L"删除编号")) return;
    p = bstSearchEx(g_root, id, NULL);
    if (!p) {
        setStatusMsg(L"删除失败：未找到该编号的书籍");
        infoBox(L"未找到该编号的书籍。", MB_ICONWARNING);
        return;
    }

    swprintf(msg, 220, L"确定删除《%s》（编号 %d）吗？", p->data.name, p->data.id);
    if (p->data.borrowed > 0)
        wcscat(msg, L"\n该书仍有未归还的借阅记录。");
    if (MessageBoxW(g_hwnd, msg, L"删除确认",
                    MB_YESNO | MB_ICONQUESTION) != IDYES) {
        setStatusMsg(L"已取消删除");
        return;
    }

    {
        wchar_t nm[NAME_LEN];
        copyW(nm, NAME_LEN, p->data.name);
        pushUndo();
        g_root = bstDelete(g_root, id, &ok);
        refreshAll();
        swprintf(msg, 220, L"已删除：《%s》（编号 %d）", nm, id);
        setStatusMsg(msg);
        logWrite(L"删除 编号=%d 书名=%s", id, nm);
    }
}

static void onModify(void)
{
    int id;
    Node *p;
    Book nb;
    int ok = 0;

    if (!readIntField(IDC_EDIT_ID, &id, L"修改编号")) return;
    p = bstSearchEx(g_root, id, NULL);
    if (!p) {
        setStatusMsg(L"修改失败：未找到该编号的书籍");
        infoBox(L"未找到该编号的书籍。", MB_ICONWARNING);
        return;
    }

    nb = p->data;
    if (!runEditDialog(&nb)) {
        setStatusMsg(L"已取消修改");
        return;
    }

    pushUndo();
    g_root = bstDelete(g_root, id, &ok);
    g_root = bstInsert(g_root, nb, &ok);
    refreshAll();
    {
        wchar_t m[160];
        swprintf(m, 160, L"已修改：《%s》（编号 %d）", nb.name, nb.id);
        setStatusMsg(m);
        logWrite(L"修改 编号=%d 书名=%s 总数=%d", nb.id, nb.name, nb.total);
    }
}

static void onDemo(void)
{
    Book demo[] = {
        {1001, L"C程序设计语言",        L"Brian W. Kernighan",   5, 2},
        {1002, L"算法导论",             L"Thomas H. Cormen",    3, 3},
        {1003, L"数据结构（C语言版）",  L"严蔚敏",               4, 1},
        {1004, L"操作系统概念",         L"Abraham Silberschatz", 3, 1},
        {1005, L"计算机组成原理",       L"唐朔飞",               2, 0},
        {1006, L"C Primer Plus",        L"Stephen Prata",       2, 1},
        {1007, L"数据库系统概论",       L"王珊",                 4, 2},
        {1008, L"深入理解计算机系统",   L"Randal E. Bryant",     1, 1}
    };
    int i, ok, cnt = (int)(sizeof(demo) / sizeof(demo[0])), added = 0;

    pushUndo();
    for (i = 0; i < cnt; i++) {
        if (bstSearchEx(g_root, demo[i].id, NULL)) continue;
        g_root = bstInsert(g_root, demo[i], &ok);
        if (ok) added++;
    }
    refreshAll();
    {
        wchar_t m[96];
        swprintf(m, 96, L"已载入 %d 条演示数据", added);
        setStatusMsg(m);
        logWrite(L"载入演示数据 %d 条", added);
    }
}

static void onSave(void)
{
    if (storageSave(g_root) == 0) {
        setStatusMsg(L"数据已保存到 books.dat");
        logWrite(L"保存数据成功，共 %d 种书籍", bstCount(g_root));
    } else {
        setStatusMsg(L"保存失败：无法写入 books.dat");
        infoBox(L"保存失败，请检查目录写权限。", MB_ICONERROR);
    }
}

static BOOL pickFile(wchar_t *buf, int n, int save)
{
    OPENFILENAMEW ofn;
    ZeroMemory(&ofn, sizeof(ofn));
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner   = g_hwnd;
    ofn.lpstrFilter = L"文本文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrFile   = buf;
    ofn.nMaxFile    = (DWORD)n;
    ofn.lpstrDefExt = L"txt";
    ofn.Flags       = OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR |
                      (save ? OFN_OVERWRITEPROMPT : OFN_FILEMUSTEXIST);
    return save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
}

static void onExport(void)
{
    wchar_t path[MAX_PATH] = L"books_export.txt";
    int n = 0;

    if (bstCount(g_root) == 0) {
        setStatusMsg(L"导出失败：暂无数据");
        infoBox(L"暂无书籍数据可导出。", MB_ICONWARNING);
        return;
    }
    if (!pickFile(path, MAX_PATH, 1)) { setStatusMsg(L"已取消导出"); return; }

    if (storageExportTxt(g_root, path, &n) == 0) {
        wchar_t m[200];
        swprintf(m, 200, L"已导出 %d 条记录到 %s", n, path);
        setStatusMsg(m);
        logWrite(L"导出 TXT：%s 共 %d 条", path, n);
    } else {
        setStatusMsg(L"导出失败：文件无法写入");
        infoBox(L"导出失败。", MB_ICONERROR);
    }
}

static void onImport(void)
{
    wchar_t path[MAX_PATH] = L"";
    int added = 0;

    if (!pickFile(path, MAX_PATH, 0)) { setStatusMsg(L"已取消导入"); return; }

    pushUndo();
    if (storageImportTxt(&g_root, path, &added) == 0) {
        refreshAll();
        {
            wchar_t m[200];
            swprintf(m, 200, L"已导入 %d 条记录（重复编号自动跳过）", added);
            setStatusMsg(m);
            logWrite(L"导入 TXT：%s 新增 %d 条", path, added);
        }
    } else {
        setStatusMsg(L"导入失败：文件无法读取");
        infoBox(L"导入失败，请检查文件是否存在。", MB_ICONERROR);
    }
}

static void onStats(void)
{
    wchar_t text[600];
    int n = bstCount(g_root);
    int h = bstHeight(g_root);
    int ideal = 0, t = n;
    int cmp = bstLastCompare();

    while (t > 1) { t >>= 1; ideal++; }

    swprintf(text, 600,
             L"书籍种类：%d 种\n"
             L"馆藏总数：%d 册\n"
             L"已借出：%d 册\n"
             L"借阅记录：%d 条（在借 %d 条）\n\n"
             L"当前树高：%d 层\n"
             L"理想树高：log2(%d) ≈ %d 层\n"
             L"累计旋转：%ld 次\n"
             L"最近一次查找比较：%d 次\n\n"
             L"结构：%s",
             n, bstSumTotal(g_root), bstCountBorrowed(g_root),
             loanCount(), loanActiveCount(),
             h, n, ideal,
             bstTotalRotations(), cmp,
             USE_AVL ? L"AVL 平衡二叉搜索树（查找稳定 O(log n)）"
                     : L"普通二叉搜索树 BST（最坏 O(n)）");

    MessageBoxW(g_hwnd, text, L"统计与性能", MB_OK | MB_ICONINFORMATION);
    logWrite(L"查看统计：结点=%d 树高=%d 旋转=%ld", n, h, bstTotalRotations());
}

static void onUndo(void)
{
    if (!doUndo()) {
        setStatusMsg(L"没有可撤销的操作");
        return;
    }
    refreshAll();
    setStatusMsg(L"已撤销上一步操作");
    logWrite(L"撤销上一步操作");
}

/* 把选中行/树结点回填到表单 */
static void fillFormFromBook(const Book *b)
{
    wchar_t buf[32];
    SetDlgItemTextW(g_hwnd, IDC_EDIT_ID, L"");
    swprintf(buf, 32, L"%d", b->id);
    SetDlgItemTextW(g_hwnd, IDC_EDIT_ID, buf);
    SetDlgItemTextW(g_hwnd, IDC_EDIT_NAME, b->name);
    SetDlgItemTextW(g_hwnd, IDC_EDIT_AUTHOR, b->author);
    swprintf(buf, 32, L"%d", b->total);
    SetDlgItemTextW(g_hwnd, IDC_EDIT_TOTAL, buf);
}

/* ------------------------------ 窗口过程 ------------------------------ */
static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE: {
        HINSTANCE hInst = (HINSTANCE)GetWindowLongPtrW(h, GWLP_HINSTANCE);

        g_hFont  = CreateFontW(-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");
        g_hFontB = CreateFontW(-15, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");
        g_hFontS = CreateFontW(-13, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                               DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
                               CLEARTYPE_QUALITY, DEFAULT_PITCH | FF_DONTCARE, L"微软雅黑");
        g_hBg = CreateSolidBrush(RGB(245, 247, 250));

        createLists(h);

        g_hVList = makeButton(h, L"列表", IDC_BTN_VLIST);
        g_hVTree = makeButton(h, L"树形结构", IDC_BTN_VTREE);
        g_hVLoan = makeButton(h, L"借阅记录", IDC_BTN_VLOAN);

        makeStatic(h, L"搜索", IDC_LBL_SEARCH);

        g_hSearch = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                                    WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL,
                                    0, 0, 10, 10, h, (HMENU)IDC_SEARCH, NULL, NULL);
        SendMessageW(g_hSearch, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(g_hSearch, EM_SETCUEBANNER, TRUE, (LPARAM)L"搜索编号 / 书名 / 作者");

        g_hSort = CreateWindowExW(0, L"COMBOBOX", L"",
                                  WS_CHILD | WS_VISIBLE | WS_TABSTOP |
                                  CBS_DROPDOWNLIST | WS_VSCROLL,
                                  0, 0, 10, 200, h, (HMENU)IDC_SORT, NULL, NULL);
        SendMessageW(g_hSort, WM_SETFONT, (WPARAM)g_hFont, TRUE);
        SendMessageW(g_hSort, CB_ADDSTRING, 0, (LPARAM)L"按编号排序");
        SendMessageW(g_hSort, CB_ADDSTRING, 0, (LPARAM)L"按书名排序");
        SendMessageW(g_hSort, CB_ADDSTRING, 0, (LPARAM)L"按作者排序");
        SendMessageW(g_hSort, CB_ADDSTRING, 0, (LPARAM)L"按馆藏数排序");
        SendMessageW(g_hSort, CB_SETCURSEL, 0, 0);

        makeStatic(h, L"编号", IDC_LBL_ID);
        makeEdit(h, IDC_EDIT_ID);
        makeStatic(h, L"书名", IDC_LBL_NAME);
        makeEdit(h, IDC_EDIT_NAME);
        makeStatic(h, L"作者", IDC_LBL_AUTHOR);
        makeEdit(h, IDC_EDIT_AUTHOR);
        makeStatic(h, L"总数", IDC_LBL_TOTAL);
        makeEdit(h, IDC_EDIT_TOTAL);
        makeStatic(h, L"借阅人", IDC_LBL_READER);
        makeEdit(h, IDC_EDIT_READER);

        makeButton(h, L"添加书籍",     IDC_BTN_ADD);
        makeButton(h, L"借阅",         IDC_BTN_BORROW);
        makeButton(h, L"归还",         IDC_BTN_RETURN);
        makeButton(h, L"删除书籍",     IDC_BTN_DELETE);
        makeButton(h, L"修改信息",     IDC_BTN_MODIFY);
        makeButton(h, L"导入 TXT",     IDC_BTN_IMPORT);
        makeButton(h, L"导出 TXT",     IDC_BTN_EXPORT);
        makeButton(h, L"撤销",         IDC_BTN_UNDO);
        makeButton(h, L"统计",         IDC_BTN_STATS);
        makeButton(h, L"载入演示数据", IDC_BTN_DEMO);
        makeButton(h, L"保存到文件",   IDC_BTN_SAVE);
        makeButton(h, L"清空输入",     IDC_BTN_CLEAR);

        g_hStatus = CreateWindowExW(0, STATUSCLASSNAMEW, NULL,
                                    WS_CHILD | WS_VISIBLE | SBARS_SIZEGRIP,
                                    0, 0, 0, 0, h, (HMENU)IDC_STATUS, NULL, NULL);
        SendMessageW(g_hStatus, WM_SETFONT, (WPARAM)g_hFont, TRUE);

        {
            WNDCLASSEXW wc;
            ZeroMemory(&wc, sizeof(wc));
            wc.cbSize        = sizeof(wc);
            wc.lpfnWndProc   = EditProc;
            wc.hInstance     = hInst;
            wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
            wc.hbrBackground = (HBRUSH)(COLOR_BTNFACE + 1);
            wc.lpszClassName = L"BookEditWnd";
            RegisterClassExW(&wc);
        }

        doLayout(h);
        setStatusMsg(L"就绪。提示：选中表格行或树结点可自动回填表单");
        SetFocus(g_hSearch);
        return 0;
    }

    case WM_SIZE:
        if (g_hList && g_hStatus) doLayout(h);
        return 0;

    case WM_ERASEBKGND: {
        HDC dc = (HDC)wp;
        RECT r;
        GetClientRect(h, &r);
        FillRect(dc, &r, g_hBg);
        return 1;
    }

    case WM_PAINT:
        if (g_view == VWTREE) {
            PAINTSTRUCT ps;
            HDC dc = BeginPaint(h, &ps);
            RECT area;
            GetClientRect(h, &area);
            {
                RECT sr;
                GetWindowRect(g_hStatus, &sr);
                area.bottom -= (sr.bottom - sr.top);
            }
            area.left   += 14;
            area.right  -= 14 + 300 + 14;
            area.top    += 44;
            area.bottom -= 14;
            paintTree(dc, area);
            EndPaint(h, &ps);
            return 0;
        }
        break;

    case WM_MOUSEMOVE:
        if (g_view == VWTREE && g_tn > 0) {
            int i, found = -1;
            int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
            for (i = 0; i < g_tn; i++) {
                int dx = mx - g_tp[i].x, dy = my - g_tp[i].y;
                if (dx * dx + dy * dy <= g_tradius * g_tradius) { found = i; break; }
            }
            if (found != g_hover) {
                g_hover = found;
                if (found >= 0) {
                    Book *b = &g_tp[found].node->data;
                    wchar_t m[200];
                    swprintf(m, 200, L"编号 %d  《%s》  %s  馆藏 %d 册  可借 %d 册",
                             b->id, b->name, b->author, b->total,
                             b->total - b->borrowed);
                    setStatusMsg(m);
                } else {
                    setStatusMsg(L"树形视图：鼠标移到结点上可查看详情，单击回填表单");
                }
                InvalidateRect(h, NULL, FALSE);
            }
            return 0;
        }
        break;

    case WM_LBUTTONDOWN:
        if (g_view == VWTREE && g_hover >= 0 && g_hover < g_tn) {
            Book *b = &g_tp[g_hover].node->data;
            fillFormFromBook(b);
            SetFocus(GetDlgItem(h, IDC_EDIT_ID));
            return 0;
        }
        break;

    case WM_CTLCOLORSTATIC: {
        HDC dc = (HDC)wp;
        SetBkMode(dc, TRANSPARENT);
        SetTextColor(dc, RGB(60, 70, 85));
        return (LRESULT)g_hBg;
    }

    case WM_DRAWITEM: {
        LPDRAWITEMSTRUCT d = (LPDRAWITEMSTRUCT)lp;
        if (d->CtlType == ODT_BUTTON) {
            drawOwnerButton(d);
            return TRUE;
        }
        break;
    }

    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = 1000;
        mm->ptMinTrackSize.y = 700;
        return 0;
    }

    case WM_NOTIFY: {
        LPNMHDR nh = (LPNMHDR)lp;
        if (nh->idFrom == IDC_LIST && nh->code == LVN_ITEMCHANGED) {
            LPNMLISTVIEW nv = (LPNMLISTVIEW)lp;
            if ((nv->uNewState & LVIS_SELECTED) && !(nv->uOldState & LVIS_SELECTED) &&
                nv->iItem >= 0) {
                wchar_t buf[NAME_LEN];
                ListView_GetItemText(g_hList, nv->iItem, 0, buf, 32);
                SetDlgItemTextW(h, IDC_EDIT_ID, buf);
                ListView_GetItemText(g_hList, nv->iItem, 1, buf, NAME_LEN);
                SetDlgItemTextW(h, IDC_EDIT_NAME, buf);
                ListView_GetItemText(g_hList, nv->iItem, 2, buf, AUTHOR_LEN);
                SetDlgItemTextW(h, IDC_EDIT_AUTHOR, buf);
                ListView_GetItemText(g_hList, nv->iItem, 3, buf, 32);
                SetDlgItemTextW(h, IDC_EDIT_TOTAL, buf);
            }
            return 0;
        }
        if (nh->idFrom == IDC_LIST && nh->code == LVN_KEYDOWN) {
            return 0;
        }
        break;
    }

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_SEARCH:
            if (HIWORD(wp) == EN_CHANGE) {
                GetWindowTextW(g_hSearch, g_query, 128);
                listRefresh();
            }
            return 0;
        case IDC_SORT:
            if (HIWORD(wp) == CBN_SELCHANGE) {
                int sel = (int)SendMessageW(g_hSort, CB_GETCURSEL, 0, 0);
                g_sort = (sel >= 0 && sel <= 3) ? sel : SORT_ID;
                listRefresh();
            }
            return 0;
        case IDC_BTN_VLIST:  setView(VWLIST);  return 0;
        case IDC_BTN_VTREE:  setView(VWTREE);  return 0;
        case IDC_BTN_VLOAN:  setView(VWLOAN);  loanListRefresh(); return 0;
        case IDC_BTN_ADD:    onAdd();    return 0;
        case IDC_BTN_BORROW: onBorrow(); return 0;
        case IDC_BTN_RETURN: onReturn(); return 0;
        case IDC_BTN_DELETE: onDelete(); return 0;
        case IDC_BTN_MODIFY: onModify(); return 0;
        case IDC_BTN_CLEAR:  clearInputs(); setStatusMsg(L"已清空输入"); return 0;
        case IDC_BTN_DEMO:   onDemo();   return 0;
        case IDC_BTN_SAVE:   onSave();   return 0;
        case IDC_BTN_IMPORT: onImport(); return 0;
        case IDC_BTN_EXPORT: onExport(); return 0;
        case IDC_BTN_UNDO:   onUndo();   return 0;
        case IDC_BTN_STATS:  onStats();  return 0;
        case IDM_DEMO:       onDemo();   return 0;
        case IDM_SAVE:       onSave();   return 0;
        case IDM_IMPORT:     onImport(); return 0;
        case IDM_EXPORT:     onExport(); return 0;
        case IDM_UNDO:       onUndo();   return 0;
        case IDM_STATS:      onStats();  return 0;
        case IDM_VIEW_LIST:  setView(VWLIST); return 0;
        case IDM_VIEW_TREE:  setView(VWTREE); return 0;
        case IDM_VIEW_LOAN:  setView(VWLOAN); loanListRefresh(); return 0;
        case IDM_SHOW_BF:
            g_showBF = !g_showBF;
            {
                HMENU hm = GetMenu(h);
                CheckMenuItem(hm, IDM_SHOW_BF, MF_BYCOMMAND |
                              (g_showBF ? MF_CHECKED : MF_UNCHECKED));
            }
            if (g_view == VWTREE) InvalidateRect(h, NULL, TRUE);
            setStatusMsg(g_showBF ? L"已显示结点高度与平衡因子" : L"已隐藏高度/平衡因子");
            return 0;
        case IDM_EXIT:
            SendMessageW(h, WM_CLOSE, 0, 0);
            return 0;
        case IDM_ABOUT:
            MessageBoxW(h,
                L"书籍借阅管理系统 v2（Win32 原生窗口）\n\n"
                L"核心算法：二叉搜索树 BST / AVL 平衡树\n"
                L"  插入、查找、删除平均 O(log n)，删除时按中序后继替换\n\n"
                L"模块划分：\n"
                L"  bst.c      树结构与平衡旋转\n"
                L"  storage.c  文件持久化、借阅记录、日志\n"
                L"  gui.c      窗口、控件、GDI 绘制\n\n"
                L"界面特性：三视图切换、实时搜索、排序、撤销、\n"
                L"TXT 导入导出、树形可视化与悬停联动、统计面板。\n\n"
                L"数据文件：books.dat（原子写入）  日志：log.txt",
                L"关于", MB_OK | MB_ICONINFORMATION);
            return 0;
        }
        break;

    case WM_CLOSE:
        if (MessageBoxW(h, L"退出前会自动保存数据到 books.dat，确定退出吗？",
                        L"退出确认", MB_YESNO | MB_ICONQUESTION) == IDYES)
            DestroyWindow(h);
        return 0;

    case WM_DESTROY:
        storageSave(g_root);
        logWrite(L"退出程序");
        freeTreeLayout();
        {
            int i;
            for (i = 0; i < UNDO_MAX; i++) {
                free(g_undo[i].books);
                free(g_undo[i].loans);
            }
        }
        loanReset();
        bstFree(g_root);
        g_root = NULL;
        if (g_hFont)  DeleteObject(g_hFont);
        if (g_hFontB) DeleteObject(g_hFontB);
        if (g_hFontS) DeleteObject(g_hFontS);
        if (g_hBg)    DeleteObject(g_hBg);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(h, msg, wp, lp);
}

/* -------------------------------- 入口 -------------------------------- */
int WINAPI wWinMain(HINSTANCE hInst, HINSTANCE hPrev, PWSTR cmd, int show)
{
    WNDCLASSEXW wc;
    HMENU hMenu, hFile, hEdit, hView, hHelp;
    INITCOMMONCONTROLSEX icc;
    MSG msg;
    HANDLE hMutex;

    (void)hPrev;
    (void)cmd;

    /* 单实例：已有窗口就激活它，避免两个进程同时写 books.dat */
    hMutex = CreateMutexW(NULL, TRUE, L"BookBorrowSystemV2Mutex");
    if (hMutex && GetLastError() == ERROR_ALREADY_EXISTS) {
        HWND old = FindWindowW(L"BookBorrowSystemV2", NULL);
        if (old) {
            ShowWindow(old, SW_RESTORE);
            SetForegroundWindow(old);
        } else {
            MessageBoxW(NULL, L"程序已经在运行中。", L"提示", MB_OK | MB_ICONINFORMATION);
        }
        CloseHandle(hMutex);
        return 0;
    }

    icc.dwSize = sizeof(icc);
    icc.dwICC  = ICC_LISTVIEW_CLASSES | ICC_BAR_CLASSES | ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    ZeroMemory(&wc, sizeof(wc));
    wc.cbSize        = sizeof(wc);
    wc.lpfnWndProc   = WndProc;
    wc.hInstance     = hInst;
    wc.hCursor       = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"BookBorrowSystemV2";
    wc.hIcon         = LoadIcon(NULL, IDI_APPLICATION);
    wc.hIconSm       = LoadIcon(NULL, IDI_APPLICATION);
    if (!RegisterClassExW(&wc)) {
        MessageBoxW(NULL, L"窗口类注册失败。", L"错误", MB_ICONERROR);
        return 1;
    }

    hFile = CreatePopupMenu();
    AppendMenuW(hFile, MF_STRING, IDM_DEMO,   L"载入演示数据(&D)");
    AppendMenuW(hFile, MF_STRING, IDM_IMPORT, L"导入 TXT(&I)...");
    AppendMenuW(hFile, MF_STRING, IDM_EXPORT, L"导出 TXT(&E)...");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, IDM_SAVE,   L"保存到文件(&S)");
    AppendMenuW(hFile, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hFile, MF_STRING, IDM_EXIT,   L"退出(&X)");

    hEdit = CreatePopupMenu();
    AppendMenuW(hEdit, MF_STRING, IDM_UNDO,  L"撤销上一步(&U)\tCtrl+Z");
    AppendMenuW(hEdit, MF_STRING, IDM_STATS, L"统计与性能(&S)...");

    hView = CreatePopupMenu();
    AppendMenuW(hView, MF_STRING, IDM_VIEW_LIST, L"列表视图(&L)\tF2");
    AppendMenuW(hView, MF_STRING, IDM_VIEW_TREE, L"树形结构(&T)\tF3");
    AppendMenuW(hView, MF_STRING, IDM_VIEW_LOAN, L"借阅记录(&R)\tF4");
    AppendMenuW(hView, MF_SEPARATOR, 0, NULL);
    AppendMenuW(hView, MF_STRING, IDM_SHOW_BF,   L"显示高度/平衡因子(&B)");

    hHelp = CreatePopupMenu();
    AppendMenuW(hHelp, MF_STRING, IDM_ABOUT, L"关于(&A)");

    hMenu = CreateMenu();
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hFile, L"文件(&F)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hEdit, L"编辑(&E)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hView, L"视图(&V)");
    AppendMenuW(hMenu, MF_POPUP, (UINT_PTR)hHelp, L"帮助(&H)");

    g_hwnd = CreateWindowExW(0, L"BookBorrowSystemV2",
                             USE_AVL ? L"书籍借阅管理系统 v2 —— AVL 平衡二叉搜索树"
                                     : L"书籍借阅管理系统 v2 —— 二叉搜索树 BST",
                             WS_OVERLAPPEDWINDOW,
                             CW_USEDEFAULT, CW_USEDEFAULT, 1180, 760,
                             NULL, hMenu, hInst, NULL);
    if (!g_hwnd) {
        MessageBoxW(NULL, L"窗口创建失败。", L"错误", MB_ICONERROR);
        return 1;
    }

    logInit();
    {
        int n = storageLoad(&g_root);
        if (n == -1) {
            setStatusMsg(L"数据文件损坏，已备份为 books_corrupt.dat，当前为空库");
            logWrite(L"数据文件损坏，已备份");
        } else if (n == -2) {
            setStatusMsg(L"部分记录损坏已跳过，原文件备份为 books_corrupt.dat");
            logWrite(L"部分记录损坏，已跳过");
        } else if (n > 0) {
            wchar_t m[96];
            swprintf(m, 96, L"已载入 %d 条书籍记录", n);
            setStatusMsg(m);
        }
    }

    refreshAll();
    setView(VWLIST);

    ShowWindow(g_hwnd, SW_SHOWNORMAL);
    ShowWindow(g_hwnd, SW_SHOW);
    UpdateWindow(g_hwnd);
    SetForegroundWindow(g_hwnd);
    (void)show;

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        if (msg.message == WM_KEYDOWN) {
            if (msg.wParam == VK_F2) { setView(VWLIST); continue; }
            if (msg.wParam == VK_F3) { setView(VWTREE); continue; }
            if (msg.wParam == VK_F4) { setView(VWLOAN); loanListRefresh(); continue; }
        }
        if (!IsDialogMessageW(g_hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    if (hMutex) CloseHandle(hMutex);
    return (int)msg.wParam;
}
