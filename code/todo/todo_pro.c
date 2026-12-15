/*==========================================================================
 *  待办任务管理器 v2.0 —— Windows 图形窗口版（纯 C / Win32 / GDI 自绘）
 *  数据结构课程设计 · 选题：基于堆与双向链表的待办任务管理器
 *  ------------------------------------------------------------------------
 *  文件结构导航（按顺序阅读）：
 *    零、配置与布局      常量、layout_ui 自适应布局、浅/深两套主题
 *    一、基础工具        GDI 绘图封装、编码转换、字符串清洗
 *    二、日期            合法性判断、比较、加减、逾期判定
 *    三、链表/哈希/堆    核心数据结构：双向链表 + 拉链哈希 + 大顶堆
 *    四、序列化/存储     快照文本、操作日志、备份、撤销重做
 *    五、排序/视图构建   七种排序、KMP 搜索、四列筛选、行缓存 build_rows
 *    六、绘制            标题栏、工具条、表格、详情、统计、状态栏、动画
 *    七、对话框          新增/修改任务的自绘对话框
 *    八、操作            增删改、完成、筛选菜单、导出、备份、复制粘贴
 *    九、窗口过程        WndProc：消息分流（鼠标、键盘、输入法、定时器）
 *    十、入口            WinMain
 *
 *  设计要点：
 *    · 三个结构共享同一批 Task 指针：链表管顺序，哈希管定位，堆管最值
 *    · 界面不直接读数据结构，先由 build_rows() 拍平成“显示行”，绘制只认行缓存
 *    · 所有布局尺寸都是变量，由 layout_ui(W,H) 在 WM_SIZE 时重算，支持全屏
 *    · 持久化用“全量快照 + 追加日志”，崩溃后可重放，坏行只跳过不崩溃
 *
 *  编译：gcc todo_pro.c -o todo_pro.exe -O2 -mwindows
 *        -lgdi32 -luser32 -limm32 -lmsimg32
 *==========================================================================*/
#define UNICODE
#define _UNICODE
#define _WIN32_WINNT 0x0601
#include <windows.h>
#include <windowsx.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include <time.h>





/*==========================================================================
 *  零、配置与布局
 *  ------------------------------------------------------------------------
 *  常量（容量、窗口尺寸）、布局变量、布局计算、主题配色、定时器与文件路径。
 *  绘图与业务代码只读这里的变量，不直接写死数字。
 *==========================================================================*/
/*------------------------- 常量 -------------------------*/
#define TITLE_LEN   128
#define TAG_LEN     32
#define REMARK_LEN  256
#define MAX_TASKS   4096
#define MAX_ROWS    8192
#define HASH_SIZE   1024

#define WIN_W       1100
#define WIN_H       720

#define HEAD_H      64
#define HEADROW_H   40
#define ROW_H       36
#define GRP_H       28

/* 标题栏里的搜索框（SB_X 是变量，随窗口居中，见 layout_ui） */
#define SB_Y        15
#define SB_W        268
#define SB_H        34

/* 所有布局尺寸都是变量，由 layout_ui() 按窗口客户区大小重新计算（全屏 / 拉伸自适应） */
static int CARD_X = 20, CARD_Y = 128, CARD_W = 740, CARD_H = 552;
static int CARD_R = 760, CARD_B = 680;
static int PANEL_X = 776, PANEL_W = 304, PANEL_R = 1080;
static int HEADROW_Y = 172, ROWS_TOP = 212;
static int SB_X = 512;
/* 右半部分三列的水平位置：标签 / 备注 靠右，标题列吃掉中间的剩余空间 */
static int COL_TITLE_R = 588, COL_TAG_L = 594, COL_TAG_R = 676, COL_REM_L = 682;

/* 按客户区尺寸重算全部布局变量（窗口拉伸 / 最大化自适应） */
static void layout_ui(int W, int H)
{
    int m = 20, pw, sMax;

    if (W < 700) W = 700;
    if (H < 520) H = 520;

    /* 右侧详情面板：按宽度取 27%，限制在 300~380 之间 */
    pw = (int)(W * 0.27);
    if (pw < 300) pw = 300;
    if (pw > 380) pw = 380;
    PANEL_W = pw;
    PANEL_R = W - m;
    PANEL_X = PANEL_R - pw;

    /* 中间列表卡片：吃掉面板左边的全部空间 */
    CARD_X = m;
    CARD_R = PANEL_X - 16;
    CARD_W = CARD_R - CARD_X;
    CARD_Y = 128;
    CARD_B = H - 40;                 /* 底部留出状态栏 */
    if (CARD_B < CARD_Y + 240) CARD_B = CARD_Y + 240;
    CARD_H = CARD_B - CARD_Y;

    HEADROW_Y = CARD_Y + 44;
    ROWS_TOP = HEADROW_Y + HEADROW_H;

    /* 备注列按卡片宽度取 12%，夹在 80~170；标签列固定 82，标题列吃掉中间所有空间 */
    {
        int remW = (int)(CARD_W * 0.12);
        if (remW < 80) remW = 80;
        if (remW > 170) remW = 170;
        COL_REM_L = CARD_R - 14 - remW;
        COL_TAG_R = COL_REM_L - 10;
        COL_TAG_L = COL_TAG_R - 82;
        COL_TITLE_R = COL_TAG_L - 12;
    }

    /* 搜索框：随窗口宽度居中，但左边不越过 512、右边给日期和主题按钮留出 360 */
    sMax = W - 360 - SB_W;
    if (sMax < 512) sMax = 512;
    SB_X = (W - SB_W) / 2;
    if (SB_X < 512) SB_X = 512;
    if (SB_X > sMax) SB_X = sMax;
}

#define SNAP_FILE   L"todo_snap.txt"
#define LOG_FILE    L"todo_log.txt"
#define BAK_FILE    L"todo_backup.txt"
#define CSV_FILE    L"todo_export.csv"

#define UNDO_MAX    40

#ifndef EM_SETCUEBANNER
#define EM_SETCUEBANNER (WM_USER + 0x1501)   /* 编辑框占位提示文字（Vista+） */
#endif

#define ID_TIMER_D  1
#define ID_TIMER_C  2
#define ID_TIMER_A  3          /* 折叠 / 换肤 的过渡动画帧 */
#define THEME_FILE  L"todo_theme.txt"

/*------------------------- 配色 -------------------------*/
/* 浅色 / 深色两套主题，运行时由 apply_theme() 统一赋值，所有绘制只认这些变量 */
static COLORREF C_BG, C_CARD, C_BORDER, C_HEADBG, C_TEXT, C_MUTED, C_FAINT;
static COLORREF C_ACCENT, C_ACCENT_D, C_ACCENT_BG, C_RED, C_RED_BG, C_AMBER;
static COLORREF C_GREEN, C_GREEN_BG, C_ROW_ALT, C_HOVER, C_LINE, C_GRP_BG, C_MULTI;
/* 补充色：表头 / 滚动条 / 胶囊 / 搜索框 等细节 */
static COLORREF C_THBG, C_CARET_OFF, C_TRACK, C_THUMB, C_TAGBG, C_FINBG, C_REPBG;
static COLORREF C_BARBG, C_INDENT, C_CHIPBD, C_CHIPX, C_DISBG, C_PRESS;
static COLORREF C_SBBG, C_SBBD, C_SBTXT, C_SBPH, C_PRIO3;
static int      g_dark = 0;        /* 0 浅色 1 深色 */

/* 切换浅色 / 深色两套配色（只改颜色变量，不负责重绘） */
static void apply_theme(int dark)
{
    g_dark = dark ? 1 : 0;
    if (!g_dark) {
        C_BG        = RGB(238,242,247);
        C_CARD      = RGB(255,255,255);
        C_BORDER    = RGB(226,232,240);
        C_HEADBG    = RGB(15,23,42);
        C_TEXT      = RGB(30,41,59);
        C_MUTED     = RGB(100,116,139);
        C_FAINT     = RGB(148,163,184);
        C_ACCENT    = RGB(59,130,246);
        C_ACCENT_D  = RGB(37,99,235);
        C_ACCENT_BG = RGB(219,234,254);
        C_RED       = RGB(220,38,38);
        C_RED_BG    = RGB(254,226,226);
        C_AMBER     = RGB(217,119,6);
        C_GREEN     = RGB(22,163,74);
        C_GREEN_BG  = RGB(220,252,231);
        C_ROW_ALT   = RGB(250,251,253);
        C_HOVER     = RGB(230,238,250);
        C_LINE      = RGB(241,245,249);
        C_GRP_BG    = RGB(248,250,252);
        C_MULTI     = RGB(236,253,245);
        C_THBG      = RGB(248,250,252);
        C_CARET_OFF = RGB(203,213,225);
        C_TRACK     = RGB(241,245,249);
        C_THUMB     = RGB(203,213,225);
        C_TAGBG     = RGB(243,244,246);
        C_FINBG     = RGB(241,245,249);
        C_REPBG     = RGB(254,243,199);
        C_BARBG     = RGB(226,232,240);
        C_INDENT    = RGB(203,213,225);
        C_CHIPBD    = RGB(191,219,254);
        C_CHIPX     = RGB(96,130,190);
        C_DISBG     = RGB(248,250,252);
        C_PRESS     = RGB(226,232,240);
        C_SBBG      = RGB(30,41,59);
        C_SBBD      = RGB(51,65,85);
        C_SBTXT     = RGB(226,232,240);
        C_SBPH      = RGB(100,116,139);
        C_PRIO3     = RGB(2,132,199);
    } else {
        C_BG        = RGB(15,20,31);
        C_CARD      = RGB(24,31,45);
        C_BORDER    = RGB(44,55,74);
        C_HEADBG    = RGB(9,13,22);
        C_TEXT      = RGB(226,232,240);
        C_MUTED     = RGB(148,163,184);
        C_FAINT     = RGB(108,124,148);
        C_ACCENT    = RGB(96,165,250);
        C_ACCENT_D  = RGB(147,197,253);
        C_ACCENT_BG = RGB(30,52,84);
        C_RED       = RGB(248,113,113);
        C_RED_BG    = RGB(62,30,32);
        C_AMBER     = RGB(251,191,36);
        C_GREEN     = RGB(74,222,128);
        C_GREEN_BG  = RGB(22,58,44);
        C_ROW_ALT   = RGB(28,36,52);
        C_HOVER     = RGB(44,56,78);
        C_LINE      = RGB(38,47,64);
        C_GRP_BG    = RGB(20,27,40);
        C_MULTI     = RGB(20,52,46);
        C_THBG      = RGB(28,36,52);
        C_CARET_OFF = RGB(71,85,105);
        C_TRACK     = RGB(38,47,64);
        C_THUMB     = RGB(71,85,105);
        C_TAGBG     = RGB(40,50,68);
        C_FINBG     = RGB(48,58,78);
        C_REPBG     = RGB(61,48,18);
        C_BARBG     = RGB(45,55,74);
        C_INDENT    = RGB(71,85,105);
        C_CHIPBD    = RGB(42,70,110);
        C_CHIPX     = RGB(130,170,220);
        C_DISBG     = RGB(30,37,51);
        C_PRESS     = RGB(52,63,84);
        C_SBBG      = RGB(17,23,36);
        C_SBBD      = RGB(44,55,74);
        C_SBTXT     = RGB(226,232,240);
        C_SBPH      = RGB(108,124,148);
        C_PRIO3     = RGB(125,211,252);
    }
}

/* 读取上次选择的主题，没有配置文件就默认浅色 */
static void theme_load(void)
{
    FILE *fp = _wfopen(THEME_FILE, L"r");
    int v = 0;
    if (fp) { if (fscanf(fp, "%d", &v) != 1) v = 0; fclose(fp); }
    apply_theme(v);
}

/* 把当前主题写进 todo_theme.txt */
static void theme_save(void)
{
    FILE *fp = _wfopen(THEME_FILE, L"w");
    if (fp) { fprintf(fp, "%d\n", g_dark); fclose(fp); }
}

/*------------------------- 数据结构 -------------------------*/
/* 一条任务：业务字段 + 算法字段（heapPos 供堆定位，prev/next 供双向链表串接） */
typedef struct Task {
    int   id;
    int   parentId;              /* 0 表示顶层任务 */
    wchar_t title[TITLE_LEN];
    wchar_t tag[TAG_LEN];
    int   priority;              /* 1~5 */
    int   year, mon, day;
    int   repeat;                /* 0 不重复 1 每天 2 每周 */
    int   isFinish;
    int   create;                /* time_t */
    int   folded;                /* 子任务是否折叠（只对父任务有意义） */
    wchar_t remark[REMARK_LEN];
    int   heapPos;               /* 堆内下标，-1 表示不在堆中 */
    int   sel;                   /* 批量选择标记 */
    struct Task *prev, *next;
} Task;

typedef struct { Task *head, *tail; int count, nextId; } TaskList;   /* 双向链表；nextId 只增不减 */

typedef struct HashNode { int id; Task *t; struct HashNode *next; } HashNode;   /* 哈希桶结点 */

/* 显示行：type 0 = 任务行，type 1 = 时间分组标题行 */
typedef struct { int type; int group; Task *t; } Row;

/*------------------------- 全局 -------------------------*/
/* 窗口与三套核心结构：链表（顺序）、哈希（定位）、堆（最值） */
static HWND     g_hwnd;
static TaskList g_list;                 /* 全部任务的双向链表 */
static HashNode *g_hash[HASH_SIZE];     /* id → 任务的拉链哈希表 */
static Task    *g_heap[MAX_TASKS];      /* 大顶堆：只放未完成任务 */
static int      g_heapN = 0;            /* 堆内元素个数 */

/* 视图行缓存：数据和界面之间的中间层，绘制只认它 */
static Row      g_rows[MAX_ROWS];
static int      g_rowN = 0;             /* 当前有多少个显示行 */
static int      g_sel = -1;             /* 选中行（行号，不是任务 id） */
static int      g_scroll = 0;           /* 首行行号，虚拟列表的滚动位置 */

/* 四列筛选条件，值全为“默认”时表示没有筛选 */
static int      g_filter = 0;        /* 0 全部 1 未完成 2 已完成 3 已过期 */
static int      g_sortMode = 0;      /* 0 紧急度 1 截止 2 优先级 3 创建 4 标题 5 分组 */
static int      g_idSort = 1;        /* ID 列箭头排序：1 正序（默认），2 倒序 */
static int      g_tagFilter = -1;    /* -1 全部 */
static int      g_prioFilter = 0;    /* 0 全部，1~5 指定优先级 */
static int      g_monthY = 0, g_monthM = 0;   /* 0 表示全部月份 */
static int      g_mYear[64], g_mMon[64], g_mN = 0;   /* 数据里出现过的年月，供日期下拉 */
static wchar_t  g_search[64] = L"";  /* 搜索关键词（标题 / 标签 / 备注），空表示不搜索 */
static int      g_focusSearch = 0;   /* 搜索框是否聚焦（决定光标闪不闪、键盘给谁） */
static int      g_caretOn = 1;       /* 光标当前是否可见（闪烁用） */
static wchar_t  g_refreshMsg[32] = L"";   /* 状态栏右侧的“已刷新 HH:MM” */
static int      g_todayY = 0, g_todayM = 0, g_todayD = 0;   /* 缓存的今天日期 */

/* 悬停与按压状态：-1 表示没有，-2 是主题按钮的特殊值 */
static int      g_hover = -1;
static int      g_hoverRow = -1;
static int      g_hoverCol = 0;      /* 1 状态 2 优先级 3 截止 4 标签 */
static int      g_pressed = -1;      /* 按下的按钮，抬起时比对是否同一个 */
static int      g_visibleRows = 0;   /* 本次绘制的可见行数（虚拟列表） */
static int      g_loadErr = 0;       /* 加载时跳过的坏行数 */

/* 撤销 / 重做：存的是整份数据的字符串快照 */
static wchar_t *g_undo[UNDO_MAX]; static int g_undoN = 0;
static wchar_t *g_redo[UNDO_MAX]; static int g_redoN = 0;

static HFONT g_fHero, g_fH2, g_fUI, g_fSmall;   /* 大标题 / 小标题 / 正文 / 小字 */





/*==========================================================================
 *  一、基础工具
 *  ------------------------------------------------------------------------
 *  GDI 绘图封装（矩形、圆角、文字、细线）、UTF-8 与宽字符互转、字符串清洗
 *==========================================================================*/
/* 填充实心矩形（卡片底、行底色、分隔块） */
static void fill_rect(HDC dc, RECT r, COLORREF c)
{
    HBRUSH b = CreateSolidBrush(c);
    FillRect(dc, &r, b);
    DeleteObject(b);
}

/* 画圆角矩形，可同时描边（按钮、胶囊、进度条） */
static void fill_round(HDC dc, RECT r, int rad, COLORREF fill, COLORREF border)
{
    HBRUSH b = CreateSolidBrush(fill);
    HPEN   p = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, p);
    RoundRect(dc, r.left, r.top, r.right, r.bottom, rad, rad);
    SelectObject(dc, ob);
    SelectObject(dc, op);
    DeleteObject(b);
    DeleteObject(p);
}

/* 统一的文字绘制：指定颜色、字体、对齐方式 */
static void draw_text(HDC dc, const wchar_t *s, RECT r, COLORREF c, HFONT f, UINT fmt)
{
    HGDIOBJ of = SelectObject(dc, f);
    SetBkMode(dc, TRANSPARENT);
    SetTextColor(dc, c);
    DrawTextW(dc, s, -1, &r, fmt);
    SelectObject(dc, of);
}

/* 量一段文字的像素宽度（排版让位、判断要不要省略号） */
static int text_w(HDC dc, const wchar_t *s, HFONT f)
{
    SIZE sz;
    HGDIOBJ of = SelectObject(dc, f);
    GetTextExtentPoint32W(dc, s, (int)wcslen(s), &sz);
    SelectObject(dc, of);
    return sz.cx;
}

/* 画一条水平细线（分隔线、表头下边线） */
static void hline(HDC dc, int x1, int x2, int y, COLORREF c)
{
    HPEN p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, x1, y, NULL);
    LineTo(dc, x2, y);
    SelectObject(dc, op);
    DeleteObject(p);
}

/* UTF-8 转宽字符（读文件时用） */
static void u8_to_w(const char *s, wchar_t *out, int n)
{
    int r = MultiByteToWideChar(CP_UTF8, 0, s, -1, out, n);
    if (r <= 0) out[0] = 0;
}

/* 宽字符转 UTF-8（写文件时用） */
static void w_to_u8(const wchar_t *s, char *out, int n)
{
    int r = WideCharToMultiByte(CP_UTF8, 0, s, -1, out, n, NULL, NULL);
    if (r <= 0) out[0] = 0;
}

/* 清掉标题里的竖线、换行等会破坏快照格式的字符 */
static void sanitize_w(wchar_t *s)
{
    for (; *s; s++)
        if (*s == L'|' || *s == L'\r' || *s == L'\n') *s = L' ';
}





/*==========================================================================
 *  二、日期
 *  ------------------------------------------------------------------------
 *  合法性判断、日期比较、相差天数、日期加减、逾期判定
 *==========================================================================*/
static int is_leap(int y) { return (y % 4 == 0 && y % 100 != 0) || (y % 400 == 0); }

/* 判断年月日是否合法（含闰年、大小月天数） */
static int date_valid(int y, int m, int d)
{
    static const int md[13] = { 0,31,28,31,30,31,30,31,31,30,31,30,31 };
    int mx;
    if (y < 2000 || y > 2099 || m < 1 || m > 12) return 0;
    mx = md[m] + ((m == 2 && is_leap(y)) ? 1 : 0);
    return d >= 1 && d <= mx;
}

/* 比较两个日期，返回 -1 / 0 / 1 */
static int date_cmp(int y1, int m1, int d1, int y2, int m2, int d2)
{
    if (y1 != y2) return y1 < y2 ? -1 : 1;
    if (m1 != m2) return m1 < m2 ? -1 : 1;
    if (d1 != d2) return d1 < d2 ? -1 : 1;
    return 0;
}

/* 取系统当天的年月日 */
static void today(int *y, int *m, int *d)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    *y = st.wYear; *m = st.wMonth; *d = st.wDay;
}

/* 两个日期相差多少天（算剩余天数、判断逾期） */
static int days_between(int y1, int m1, int d1, int y2, int m2, int d2)
{
    struct tm a, b;
    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    a.tm_year = y1 - 1900; a.tm_mon = m1 - 1; a.tm_mday = d1; a.tm_hour = 12;
    b.tm_year = y2 - 1900; b.tm_mon = m2 - 1; b.tm_mday = d2; b.tm_hour = 12;
    return (int)((mktime(&a) - mktime(&b)) / 86400);
}

/* 日期加若干天（重复任务顺延用） */
static void date_add(int *y, int *m, int *d, int days)
{
    struct tm t;
    memset(&t, 0, sizeof t);
    t.tm_year = *y - 1900; t.tm_mon = *m - 1; t.tm_mday = *d + days; t.tm_hour = 12;
    mktime(&t);
    *y = t.tm_year + 1900; *m = t.tm_mon + 1; *d = t.tm_mday;
}

/* 未完成且已过截止日，即为逾期 */
static int is_overdue(const Task *t)
{
    int y, m, d;
    if (t->isFinish) return 0;
    today(&y, &m, &d);
    return date_cmp(t->year, t->mon, t->day, y, m, d) < 0;
}





/*==========================================================================
 *  三、链表 / 哈希 / 堆
 *  ------------------------------------------------------------------------
 *  三个核心结构：双向链表管顺序，拉链哈希管定位，大顶堆管最值
 *==========================================================================*/
/* 初始化双向链表的头尾指针 */
static void list_init(void)
{
    g_list.head = g_list.tail = NULL;
    g_list.count = 0;
    g_list.nextId = 1;
}

/* 尾插一个任务结点，O(1) */
static void list_append(Task *t)
{
    t->prev = g_list.tail;
    t->next = NULL;
    if (g_list.tail) g_list.tail->next = t;
    else             g_list.head = t;
    g_list.tail = t;
    g_list.count++;
    if (t->id >= g_list.nextId) g_list.nextId = t->id + 1;
}

/* 从链表上摘下结点（不释放内存） */
static void list_unlink(Task *t)
{
    if (t->prev) t->prev->next = t->next;
    else         g_list.head = t->next;
    if (t->next) t->next->prev = t->prev;
    else         g_list.tail = t->prev;
    g_list.count--;
}

/* ---- 哈希表：ID -> 任务指针 ---- */
static unsigned hash_idx(int id) { return (unsigned)((unsigned)id * 2654435761u) % HASH_SIZE; }

/* 把一个任务挂进哈希桶（按 id 索引） */
static void hash_put(Task *t)
{
    unsigned k = hash_idx(t->id);
    HashNode *n = (HashNode *)malloc(sizeof(HashNode));
    if (!n) return;
    n->id = t->id;
    n->t = t;
    n->next = g_hash[k];
    g_hash[k] = n;
}

/* 按 id 删除哈希结点 */
static void hash_del(Task *t)
{
    unsigned k = hash_idx(t->id);
    HashNode **pp = &g_hash[k];
    while (*pp) {
        if ((*pp)->t == t) {
            HashNode *d = *pp;
            *pp = d->next;
            free(d);
            return;
        }
        pp = &(*pp)->next;
    }
}

/* 按 id 查任务指针，平均 O(1) */
static Task *hash_get(int id)
{
    HashNode *n = g_hash[hash_idx(id)];
    while (n) {
        if (n->id == id) return n->t;
        n = n->next;
    }
    return NULL;
}

/* 清空整张哈希表 */
static void hash_clear(void)
{
    int i;
    for (i = 0; i < HASH_SIZE; i++) {
        HashNode *n = g_hash[i];
        while (n) { HashNode *x = n->next; free(n); n = x; }
        g_hash[i] = NULL;
    }
}

static Task *list_find(int id) { return hash_get(id); }

/* 堆的比较规则：优先级大者优先，同级则日期早者优先 */
static int heap_cmp(const Task *a, const Task *b)
{
    if (a->priority != b->priority)
        return a->priority > b->priority ? 1 : -1;
    {
        int c = date_cmp(a->year, a->mon, a->day, b->year, b->mon, b->day);
        return c < 0 ? 1 : (c > 0 ? -1 : 0);
    }
}

/* 交换两个堆元素，同时同步它们的 heapPos */
static void heap_swap(int i, int j)
{
    Task *a = g_heap[i], *b = g_heap[j];
    g_heap[i] = b; g_heap[j] = a;
    b->heapPos = i; a->heapPos = j;
}

/* 上浮调整：比父结点大就往上走 */
static void heap_sift_up(int i)
{
    while (i > 0) {
        int p = (i - 1) / 2;
        if (heap_cmp(g_heap[i], g_heap[p]) > 0) { heap_swap(i, p); i = p; }
        else break;
    }
}

/* 下沉调整：和较大的孩子交换 */
static void heap_sift_down(int i)
{
    for (;;) {
        int l = 2 * i + 1, r = l + 1, m = i;
        if (l < g_heapN && heap_cmp(g_heap[l], g_heap[m]) > 0) m = l;
        if (r < g_heapN && heap_cmp(g_heap[r], g_heap[m]) > 0) m = r;
        if (m == i) break;
        heap_swap(i, m);
        i = m;
    }
}

/* 新任务入堆：放末尾再上浮 */
static void heap_add(Task *t)
{
    if (!t || t->isFinish || t->heapPos >= 0) return;
    if (g_heapN >= MAX_TASKS) return;
    g_heap[g_heapN] = t;
    t->heapPos = g_heapN;
    g_heapN++;
    heap_sift_up(g_heapN - 1);
}

/* 任意位置出堆：末尾补位后双向调整 */
static void heap_remove(Task *t)
{
    int i, last;
    if (!t || t->heapPos < 0) return;
    i = t->heapPos;
    g_heapN--;
    last = g_heapN;
    if (i != last) {
        g_heap[i] = g_heap[last];
        g_heap[i]->heapPos = i;
        t->heapPos = -1;
        heap_sift_up(i);
        heap_sift_down(i);
    } else {
        t->heapPos = -1;
    }
}

/* 任务字段改了，原地修正堆序 */
static void heap_update(Task *t)
{
    if (!t) return;
    if (t->isFinish) { heap_remove(t); return; }
    if (t->heapPos < 0) { heap_add(t); return; }
    heap_sift_up(t->heapPos);
    heap_sift_down(t->heapPos);
}

/* 清空堆，并复位所有 heapPos */
static void heap_clear(void)
{
    for (int i = 0; i < g_heapN; i++) g_heap[i]->heapPos = -1;
    g_heapN = 0;
}

/* 从链表整体重建堆（O(n) 建堆） */
static void heap_rebuild(void)
{
    g_heapN = 0;
    for (Task *p = g_list.head; p; p = p->next) p->heapPos = -1;
    for (Task *p = g_list.head; p; p = p->next) heap_add(p);
}

static Task *heap_top(void) { return g_heapN > 0 ? g_heap[0] : NULL; }





/*==========================================================================
 *  四、序列化 / 存储 / 撤销
 *  ------------------------------------------------------------------------
 *  记录编解码、全量快照、追加日志、自动备份、撤销重做栈
 *==========================================================================*/
/* 把一条任务序列化成 13 列竖线分隔的文本 */
static void rec_format(const Task *t, wchar_t *out, int cap)
{
    _snwprintf(out, cap, L"%d|%d|%d|%d|%d|%d|%d|%d|%d|%s|%s|%s|%d",
               t->id, t->parentId, t->priority, t->year, t->mon, t->day,
               t->repeat, t->isFinish, t->create,
               t->tag, t->title, t->remark, t->folded ? 1 : 0);
    out[cap - 1] = 0;
}

/* 按竖线把一行记录切成字段数组 */
static void split_w(wchar_t *s, wchar_t **f, int maxf, int *outN)
{
    int n = 0;
    wchar_t *p = s;
    f[n++] = p;
    while (*p && n < maxf) {
        if (*p == L'|') { *p = 0; f[n++] = p + 1; }
        p++;
    }
    *outN = n;
}

/* 一行文本解析回 Task，字段不足判为坏行 */
static int rec_parse(wchar_t *line, Task *t)
{
    wchar_t *f[13];
    int n = 0;
    split_w(line, f, 13, &n);
    if (n < 12) return 0;

    memset(t, 0, sizeof(Task));
    t->id = _wtoi(f[0]);
    t->parentId = _wtoi(f[1]);
    t->priority = _wtoi(f[2]);
    t->year = _wtoi(f[3]);
    t->mon = _wtoi(f[4]);
    t->day = _wtoi(f[5]);
    t->repeat = _wtoi(f[6]);
    t->isFinish = _wtoi(f[7]);
    t->create = _wtoi(f[8]);
    wcsncpy(t->tag, f[9], TAG_LEN - 1);
    wcsncpy(t->title, f[10], TITLE_LEN - 1);
    wcsncpy(t->remark, f[11], REMARK_LEN - 1);
    t->folded = (n >= 13) ? (_wtoi(f[12]) ? 1 : 0) : 0;   /* 旧格式没有第 13 列，默认展开 */
    t->heapPos = -1;
    if (t->id <= 0) return 0;
    if (t->priority < 1 || t->priority > 5) t->priority = 3;
    return 1;
}

/* 把全部任务拍成一个字符串（撤销栈用） */
static wchar_t *state_save(void)
{
    size_t cap = (size_t)g_list.count * 640 + 256;
    wchar_t *buf = (wchar_t *)calloc(cap, sizeof(wchar_t));
    wchar_t line[768];
    if (!buf) return NULL;
    for (Task *p = g_list.head; p; p = p->next) {
        rec_format(p, line, 768);
        if (wcslen(buf) + wcslen(line) + 2 < cap) {
            wcscat(buf, line);
            wcscat(buf, L"\n");
        }
    }
    return buf;
}

/* 从一个字符串恢复全部任务（撤销/重做用） */
static void state_restore(const wchar_t *s)
{
    wchar_t *copy, *p, *line;
    Task *t;

    /* 清空 */
    while (g_list.head) {
        Task *x = g_list.head;
        g_list.head = x->next;
        free(x);
    }
    heap_clear();
    hash_clear();
    list_init();
    g_sel = -1;

    if (!s) return;
    copy = _wcsdup(s);
    if (!copy) return;

    p = copy;
    while (*p) {
        line = p;
        while (*p && *p != L'\n') p++;
        if (*p == L'\n') { *p = 0; p++; }
        if (!*line) continue;
        t = (Task *)calloc(1, sizeof(Task));
        if (!t) break;
        if (!rec_parse(line, t)) { free(t); continue; }
        if (hash_get(t->id)) { free(t); continue; }   /* 去重 */
        list_append(t);
        hash_put(t);
    }
    free(copy);
    heap_rebuild();
}

/* 产生新操作时清空重做栈 */
static void redo_clear(void)
{
    for (int i = 0; i < g_redoN; i++) { free(g_redo[i]); g_redo[i] = NULL; }
    g_redoN = 0;
}

/* 操作前压栈，最多保留 40 层 */
static void undo_push(void)
{
    wchar_t *s = state_save();
    if (!s) return;
    if (g_undoN == UNDO_MAX) {
        free(g_undo[0]);
        memmove(&g_undo[0], &g_undo[1], sizeof(g_undo[0]) * (UNDO_MAX - 1));
        g_undoN--;
    }
    g_undo[g_undoN++] = s;
    redo_clear();
}

/* 撤销一步 */
static void do_undo(void)
{
    wchar_t *cur;
    if (g_undoN == 0) return;
    cur = state_save();
    if (!cur) return;
    if (g_redoN < UNDO_MAX) g_redo[g_redoN++] = cur;
    else free(cur);
    state_restore(g_undo[--g_undoN]);
    free(g_undo[g_undoN]);
}

/* 重做一步 */
static void do_redo(void)
{
    wchar_t *cur;
    if (g_redoN == 0) return;
    cur = state_save();
    if (!cur) return;
    if (g_undoN < UNDO_MAX) g_undo[g_undoN++] = cur;
    else free(cur);
    state_restore(g_redo[--g_redoN]);
    free(g_redo[g_redoN]);
}

/* 以只读方式打开快照文件 */
static FILE *open_utf8(const wchar_t *name, const char *mode)
{
    return _wfopen(name, L"r");
}

/* 往日志文件追加一行 */
static void log_append(const wchar_t *line)
{
    FILE *fp = _wfopen(LOG_FILE, L"a");
    char buf[2048];
    if (!fp) return;
    w_to_u8(line, buf, sizeof buf);
    fprintf(fp, "%s\n", buf);
    fclose(fp);
}

/* 记录“新增 / 修改”操作：U|记录 */
static void log_upsert(Task *t)
{
    wchar_t line[768], rec[640];
    rec_format(t, rec, 640);
    _snwprintf(line, 768, L"U|%s", rec);
    log_append(line);
}

/* 记录“删除”操作：D|编号 */
static void log_delete(int id)
{
    wchar_t line[64];
    _snwprintf(line, 64, L"D|%d", id);
    log_append(line);
}

/* 退出时写全量快照，并把已吸收的日志清空 */
static void storage_save_full(void)
{
    FILE *fp = _wfopen(SNAP_FILE, L"w");
    char buf[2048];
    if (!fp) return;
    fprintf(fp, "#snapshot v2\n");
    for (Task *p = g_list.head; p; p = p->next) {
        wchar_t line[768];
        rec_format(p, line, 768);
        w_to_u8(line, buf, sizeof buf);
        fprintf(fp, "%s\n", buf);
    }
    fclose(fp);

    /* 日志已被快照吸收，清空 */
    fp = _wfopen(LOG_FILE, L"w");
    if (fp) fclose(fp);
}

/* 启动时读快照、重放日志、重建哈希与堆 */
static void storage_load(void)
{
    FILE *fp;
    char line[2048];
    wchar_t wline[1024];

    g_loadErr = 0;
    list_init();
    heap_clear();
    hash_clear();

    fp = open_utf8(SNAP_FILE, "r");
    if (fp) {
        while (fgets(line, sizeof line, fp)) {
            size_t n = strlen(line);
            Task *t;
            while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
            if (!line[0] || line[0] == '#') continue;
            u8_to_w(line, wline, 1024);
            t = (Task *)calloc(1, sizeof(Task));
            if (!t) break;
            if (!rec_parse(wline, t)) { g_loadErr++; free(t); continue; }
            if (hash_get(t->id)) { g_loadErr++; free(t); continue; }
            list_append(t);
            hash_put(t);
        }
        fclose(fp);
    }

    fp = open_utf8(LOG_FILE, "r");
    if (fp) {
        while (fgets(line, sizeof line, fp)) {
            size_t n = strlen(line);
            while (n && (line[n - 1] == '\n' || line[n - 1] == '\r')) line[--n] = 0;
            if (!line[0]) continue;
            u8_to_w(line, wline, 1024);

            if (wline[0] == L'U' && wline[1] == L'|') {
                Task tmp;
                Task *old, *nt;
                if (!rec_parse(wline + 2, &tmp)) { g_loadErr++; continue; }
                old = hash_get(tmp.id);
                if (old) { hash_del(old); list_unlink(old); free(old); }
                nt = (Task *)calloc(1, sizeof(Task));
                if (!nt) break;
                *nt = tmp;
                list_append(nt);
                hash_put(nt);
            } else if (wline[0] == L'D' && wline[1] == L'|') {
                int id = _wtoi(wline + 2);
                Task *old = hash_get(id);
                if (old) { hash_del(old); list_unlink(old); free(old); }
            } else {
                g_loadErr++;
            }
        }
        fclose(fp);
    }

    g_list.nextId = 1;
    for (Task *p = g_list.head; p; p = p->next)
        if (p->id >= g_list.nextId) g_list.nextId = p->id + 1;

    heap_rebuild();
}





/*==========================================================================
 *  五、排序 / 视图构建
 *  ------------------------------------------------------------------------
 *  七种比较函数、KMP 搜索、四列筛选、父子展开、行缓存 build_rows
 *==========================================================================*/
/* 排序：按编号升序 */
static int cmp_id_asc(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    return a->id < b->id ? -1 : (a->id > b->id ? 1 : 0);
}

/* 排序：按编号降序 */
static int cmp_id_desc(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    return a->id > b->id ? -1 : (a->id < b->id ? 1 : 0);
}

/* 排序：紧急度（优先级 → 截止日期 → 创建时间） */
static int cmp_urgency(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    int c;
    if (a->priority != b->priority) return a->priority > b->priority ? -1 : 1;
    c = date_cmp(a->year, a->mon, a->day, b->year, b->mon, b->day);
    if (c) return c;
    return a->id < b->id ? -1 : 1;
}

/* 排序：按截止日期从早到晚 */
static int cmp_date(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    int c = date_cmp(a->year, a->mon, a->day, b->year, b->mon, b->day);
    if (c) return c;
    return a->id < b->id ? -1 : 1;
}

/* 排序：按创建时间从新到旧 */
static int cmp_create(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    if (a->create != b->create) return a->create > b->create ? -1 : 1;
    return a->id < b->id ? -1 : 1;
}

/* 排序：按标题字符序 */
static int cmp_title(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    return wcscmp(a->title, b->title);
}

/* 分组视图：先按时间分组，再按紧急度 */
static int group_of(const Task *t);

/* 排序：按时间分组（今天、明天、本周……） */
static int cmp_group(const void *pa, const void *pb)
{
    Task *a = *(Task *const *)pa, *b = *(Task *const *)pb;
    int ga = group_of(a), gb = group_of(b);
    if (ga != gb) return ga < gb ? -1 : 1;
    return cmp_urgency(pa, pb);
}

/* 英文字母转小写，让搜索忽略大小写 */
static wchar_t kw_lower(wchar_t c)
{
    if (c >= L'A' && c <= L'Z') return (wchar_t)(c - L'A' + L'a');
    return c;
}

/* KMP 子串匹配：模式串预处理 + 主串单向扫描 */
static int kmp_contains(const wchar_t *s, const wchar_t *p)
{
    int n = (int)wcslen(s), m = (int)wcslen(p), i, j;
    static int fail[64];

    if (m == 0) return 1;
    if (n < m) return 0;

    fail[0] = 0;
    for (i = 1; i < m; i++) {
        int k = fail[i - 1];
        while (k > 0 && kw_lower(p[i]) != kw_lower(p[k])) k = fail[k - 1];
        if (kw_lower(p[i]) == kw_lower(p[k])) k++;
        fail[i] = k;
    }
    j = 0;
    for (i = 0; i < n; i++) {
        while (j > 0 && kw_lower(s[i]) != kw_lower(p[j])) j = fail[j - 1];
        if (kw_lower(s[i]) == kw_lower(p[j])) j++;
        if (j == m) return 1;
    }
    return 0;
}

/* 标题 / 标签 / 备注任意一处命中关键词即通过 */
static int match_search(const Task *t)
{
    if (!g_search[0]) return 1;
    if (kmp_contains(t->title, g_search)) return 1;
    if (kmp_contains(t->remark, g_search)) return 1;
    if (kmp_contains(t->tag, g_search)) return 1;
    return 0;
}

/* 一行是否通过当前四列筛选与关键词搜索 */
static int row_matches(const Task *t)
{
    if (g_filter == 1 && t->isFinish) return 0;
    if (g_filter == 2 && !t->isFinish) return 0;
    if (g_filter == 3 && !is_overdue(t)) return 0;
    if (!match_search(t)) return 0;
    if (g_prioFilter && t->priority != g_prioFilter) return 0;
    if (g_monthY) {
        if (t->year != g_monthY) return 0;              /* 整年：只比年份 */
        if (g_monthM && t->mon != g_monthM) return 0;   /* 具体月份时再比月份 */
    }
    if (g_tagFilter >= 0) {
        /* 标签过滤：从当前任务集合里取第 N 个去重标签 */
        /* 由 build_rows 传入实际标签，这里只做占位，见 match_tag */
    }
    return 1;
}

/* 收集数据里出现过的年月，供日期下拉使用 */
static void collect_months(void)
{
    int i, j;
    g_mN = 0;
    for (Task *p = g_list.head; p; p = p->next) {
        int found = 0;
        for (i = 0; i < g_mN; i++)
            if (g_mYear[i] == p->year && g_mMon[i] == p->mon) { found = 1; break; }
        if (!found && g_mN < 64) { g_mYear[g_mN] = p->year; g_mMon[g_mN] = p->mon; g_mN++; }
    }
    for (i = 0; i < g_mN; i++)
        for (j = i + 1; j < g_mN; j++)
            if (g_mYear[i] * 12 + g_mMon[i] > g_mYear[j] * 12 + g_mMon[j]) {
                int ty = g_mYear[i], tm = g_mMon[i];
                g_mYear[i] = g_mYear[j]; g_mMon[i] = g_mMon[j];
                g_mYear[j] = ty; g_mMon[j] = tm;
            }
}

/* 收集去重后的标签列表，供标签下拉使用 */
static int collect_tags(wchar_t tags[][TAG_LEN], int maxN)
{
    int n = 0;
    for (Task *p = g_list.head; p; p = p->next) {
        int i, found = 0;
        if (!p->tag[0]) continue;
        for (i = 0; i < n; i++) if (!wcscmp(tags[i], p->tag)) { found = 1; break; }
        if (!found && n < maxN) { wcsncpy(tags[n], p->tag, TAG_LEN - 1); tags[n][TAG_LEN - 1] = 0; n++; }
    }
    return n;
}

/* 判断某任务是否带子任务 */
static int has_children(int id)
{
    for (Task *p = g_list.head; p; p = p->next)
        if (p->parentId == id) return 1;
    return 0;
}

/* 统计子任务总数与已完成数（父行进度条用） */
static void child_counts(int id, int *done, int *total)
{
    *done = 0; *total = 0;
    for (Task *p = g_list.head; p; p = p->next) {
        if (p->parentId == id) { (*total)++; if (p->isFinish) (*done)++; }
    }
}

/* 判断任务属于哪个时间分组 */
static int group_of(const Task *t)
{
    int y, m, d, gap;
    if (t->isFinish) return 4;
    today(&y, &m, &d);
    gap = days_between(t->year, t->mon, t->day, y, m, d);
    if (gap < 0) return 0;
    if (gap == 0) return 1;
    if (gap <= 3) return 2;
    return 3;
}

/* 时间分组的显示名 */
static const wchar_t *group_name(int g)
{
    switch (g) {
    case 0: return L"已过期";
    case 1: return L"今天到期";
    case 2: return L"三天内到期";
    case 3: return L"之后要做";
    default: return L"已完成";
    }
}

/* 标签筛选：当前选中的标签是否命中 */
static int match_tag(Task *t)
{
    wchar_t tags[64][TAG_LEN];
    int n;
    if (g_tagFilter < 0) return 1;
    n = collect_tags(tags, 64);
    if (g_tagFilter >= n) return 1;
    return !wcscmp(t->tag, tags[g_tagFilter]);
}

/* 生成显示行缓存：筛选 + 排序 + 父子展开 + 分组头 */
static void build_rows(void)
{
    static Task *top[MAX_TASKS];
    int nTop = 0, i;
    int lastGroup = -99;

    g_rowN = 0;

    /* ID 箭头排序：只对顶层任务按 ID 排，子任务依旧紧跟在各自父任务的下一行（子任务内部也按 ID 排） */

    for (Task *p = g_list.head; p && nTop < MAX_TASKS; p = p->next) {
        if (p->parentId != 0) continue;    /* 子任务跟随父任务显示 */
        if (!match_tag(p)) continue;
        if (!row_matches(p)) {
            /* 父任务本身没命中，但只要有子任务命中就照样显示，避免搜索结果断链 */
            int childHit = 0;
            for (Task *q = g_list.head; q; q = q->next) {
                if (q->parentId != p->id) continue;
                if (!row_matches(q) || !match_tag(q)) continue;
                childHit = 1;
                break;
            }
            if (!childHit) continue;
        }
        top[nTop++] = p;
    }

    switch (g_sortMode) {
    case 1: qsort(top, nTop, sizeof(Task *), cmp_date); break;
    case 2: qsort(top, nTop, sizeof(Task *), cmp_urgency); break;
    case 3: qsort(top, nTop, sizeof(Task *), cmp_create); break;
    case 4: qsort(top, nTop, sizeof(Task *), cmp_title); break;
    case 5: qsort(top, nTop, sizeof(Task *), cmp_group); break;
    default: qsort(top, nTop, sizeof(Task *), cmp_urgency); break;
    }
    /* ID 列箭头优先：点一下按 ID 正序 / 再点按倒序 */
    if (g_idSort == 1)      qsort(top, nTop, sizeof(Task *), cmp_id_asc);
    else if (g_idSort == 2) qsort(top, nTop, sizeof(Task *), cmp_id_desc);

for (i = 0; i < nTop && g_rowN < MAX_ROWS - 64; i++) {
        Task *p = top[i];
        if (g_sortMode == 5) {
            int g = group_of(p);
            if (g != lastGroup) {
                g_rows[g_rowN].type = 1;
                g_rows[g_rowN].group = g;
                g_rows[g_rowN].t = NULL;
                g_rowN++;
                lastGroup = g;
            }
        }
        g_rows[g_rowN].type = 0;
        g_rows[g_rowN].group = group_of(p);
        g_rows[g_rowN].t = p;
        g_rowN++;

        /* 子任务：跟随父任务，按紧急度排序；父任务折叠时整组收起（搜索时强制展开，保证命中行可见） */
        if (p->folded && !g_search[0]) continue;
        {
            static Task *kids[MAX_TASKS];
            int nk = 0;
            for (Task *q = g_list.head; q && nk < MAX_TASKS; q = q->next) {
                if (q->parentId != p->id) continue;
                if (!row_matches(q)) continue;
                if (!match_tag(q)) continue;
                kids[nk++] = q;
            }
            if (nk > 1) {
                /* 子任务按 ID 顺序排列，让 1.1 / 1.2 / 1.3 的编号与显示顺序一致 */
                if (g_idSort == 2) qsort(kids, nk, sizeof(Task *), cmp_id_desc);
                else               qsort(kids, nk, sizeof(Task *), cmp_id_asc);
            }
            for (int k = 0; k < nk && g_rowN < MAX_ROWS; k++) {
                g_rows[g_rowN].type = 0;
                g_rows[g_rowN].group = g_rows[g_rowN - 1].group;
                g_rows[g_rowN].t = kids[k];
                g_rowN++;
            }
        }
    }

    if (g_sel >= g_rowN) g_sel = g_rowN - 1;
    if (g_sel < 0 && g_rowN > 0) g_sel = 0;
    /* 选中项不能是分组标题行 */
    while (g_sel >= 0 && g_sel < g_rowN && g_rows[g_sel].type == 1) g_sel++;
    if (g_sel >= g_rowN) {
        g_sel = g_rowN - 1;
        while (g_sel >= 0 && g_rows[g_sel].type == 1) g_sel--;
    }
    if (g_scroll > g_rowN - 1) g_scroll = g_rowN - 1;
    if (g_scroll < 0) g_scroll = 0;
}

/* 重算行缓存，并修正选中项与滚动位置 */
static void refresh_view(void)
{
    build_rows();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 取当前选中的任务 */
static Task *cur_task(void)
{
    if (g_sel >= 0 && g_sel < g_rowN && g_rows[g_sel].type == 0) return g_rows[g_sel].t;
    return NULL;
}

/* 当前选中的任务个数 */
static int sel_count(void)
{
    int n = 0;
    for (Task *p = g_list.head; p; p = p->next) if (p->sel) n++;
    return n;
}

/* 清空所有多选标记 */
static void sel_clear(void)
{
    for (Task *p = g_list.head; p; p = p->next) p->sel = 0;
}

/* Ctrl 点击时切换某条任务的选择状态 */
static void sel_toggle(Task *t)
{
    if (!t) return;
    t->sel = !t->sel;
}





/*==========================================================================
 *  六、绘制
 *  ------------------------------------------------------------------------
 *  标题栏、工具条、表格、详情、统计、状态栏，双缓冲绘制与过渡动画
 *==========================================================================*/
typedef struct { int id; const wchar_t *label; RECT rc; int dynamic; } Btn;
static Btn g_btns[20];
static int g_btnN = 0;

/* 注册一个工具条按钮（编号、文字、位置） */
static void add_btn(int id, const wchar_t *label, int x, int y, int w, int h)
{
    g_btns[g_btnN].id = id;
    g_btns[g_btnN].label = label;
    g_btns[g_btnN].rc.left = x; g_btns[g_btnN].rc.top = y;
    g_btns[g_btnN].rc.right = x + w; g_btns[g_btnN].rc.bottom = y + h;
    g_btns[g_btnN].dynamic = 0;
    g_btnN++;
}

/* 按当前窗口宽度摆放工具条按钮 */
static void layout_buttons(void)
{
    int y = 72, h = 34, x = 20;
    g_btnN = 0;

    add_btn(1, L"＋ 新增", x, y, 96, h); x += 104;
    add_btn(2, L"＋ 子任务", x, y, 100, h); x += 108;
    add_btn(3, L"修改", x, y, 80, h); x += 88;
    add_btn(4, L"删除", x, y, 80, h); x += 88;
    add_btn(5, L"完成", x, y, 80, h); x += 88;
    add_btn(6, L"撤销完成", x, y, 102, h); x += 110;
    add_btn(9, L"导出 CSV", x, y, 100, h); x += 108;
    add_btn(10, L"恢复备份", x, y, 104, h); x += 112;
    add_btn(17, L"↶ 撤销", x, y, 78, h); x += 86;
    add_btn(18, L"↷ 重做", x, y, 78, h); x += 86;
    add_btn(15, L"排序 ▾", x, y, 78, h);
}

/* 排序方式的显示名 */
static const wchar_t *sort_mode_name(int m)
{
    switch (m) {
    case 1: return L"截止日期";
    case 2: return L"优先级";
    case 3: return L"创建时间";
    case 4: return L"标题";
    case 5: return L"时间分组";
    default: return L"紧急度(堆)";
    }
}

/* 当前排序的完整描述（含 ID 方向） */
static const wchar_t *sort_name(void)
{
    if (g_idSort == 1) return L"ID 正序";
    if (g_idSort == 2) return L"ID 倒序";
    return sort_mode_name(g_sortMode);
}

/* 按钮此刻是否可用（没有选中时不亮修改/删除） */
static int btn_enabled(int id)
{
    if (id >= 2 && id <= 6) return (cur_task() != NULL || sel_count() > 0);
    if (id == 17) return g_undoN > 0;
    if (id == 18) return g_redoN > 0;
    return 1;
}

/* 坐标命中的按钮编号，未命中返回 -1 */
static int hit_button(int x, int y)
{
    for (int i = 0; i < g_btnN; i++) {
        RECT r = g_btns[i].rc;
        if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return g_btns[i].id;
    }
    return -1;
}

/* 坐标命中的表头筛选列：1 状态 2 优先级 3 日期 4 标签 */
static int hit_filter_col(int x, int y)
{
    if (y < CARD_Y + 44 || y >= CARD_Y + 44 + HEADROW_H) return 0;
    if (x >= CARD_X + 60  && x < CARD_X + 144) return 1;
    if (x >= CARD_X + 146 && x < CARD_X + 246) return 2;
    if (x >= CARD_X + 248 && x < CARD_X + 354) return 3;
    if (x >= COL_TAG_L - 6 && x < COL_TAG_R + 6) return 4;
    return 0;
}

/* 画下拉用的小三角 */
static void draw_caret(HDC dc, int cx, int cy, COLORREF c)
{
    HPEN p = CreatePen(PS_SOLID, 1, c);
    HGDIOBJ op = SelectObject(dc, p);
    MoveToEx(dc, cx - 4, cy - 2, NULL);
    LineTo(dc, cx, cy + 2);
    LineTo(dc, cx + 4, cy - 2);
    SelectObject(dc, op);
    DeleteObject(p);
}

/* 画排序三角（向上 / 向下） */
static void draw_tri(HDC dc, int cx, int cy, int dir, COLORREF c)
{
    POINT pt[3];
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    pt[0].x = cx - 4; pt[0].y = cy + (dir < 0 ? 3 : -3);
    pt[1].x = cx + 4; pt[1].y = pt[0].y;
    pt[2].x = cx;     pt[2].y = cy + (dir < 0 ? -2 : 2);
    Polygon(dc, pt, 3);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(b);
}

/* 画折叠三角 ▾ / ▸ */
static void draw_caret_fold(HDC dc, int cx, int cy, int open, COLORREF c)
{
    POINT pt[3];
    HBRUSH b = CreateSolidBrush(c);
    HGDIOBJ ob = SelectObject(dc, b);
    HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
    if (open) {
        pt[0].x = cx - 4; pt[0].y = cy - 2;
        pt[1].x = cx + 4; pt[1].y = cy - 2;
        pt[2].x = cx;     pt[2].y = cy + 3;
    } else {
        pt[0].x = cx - 2; pt[0].y = cy - 4;
        pt[1].x = cx - 2; pt[1].y = cy + 4;
        pt[2].x = cx + 3; pt[2].y = cy;
    }
    Polygon(dc, pt, 3);
    SelectObject(dc, op);
    SelectObject(dc, ob);
    DeleteObject(b);
}

/* 折叠三角热区：命中返回行号，只对带子任务的父任务生效 */
static int row_at(int x, int y);
/* 命中折叠三角时返回行号 */
static int hit_fold(int x, int y, int *rowOut)
{
    int r;
    if (x < CARD_X + 344 || x >= CARD_X + 374) return 0;
    r = row_at(x, y);
    if (r < 0 || g_rows[r].type != 0) return 0;
    if (!has_children(g_rows[r].t->id)) return 0;
    *rowOut = r;
    return 1;
}

/* 命中 ID 表头整格（箭头附近都算） */
static int hit_id_sort(int x, int y)
{
    if (y < CARD_Y + 44 || y >= CARD_Y + 44 + HEADROW_H) return 0;
    if (x < CARD_X + 8 || x >= CARD_X + 60) return 0;
    return 1;
}

/* 标题栏右上角的「浅色 / 深色」切换按钮热区 */
static RECT g_themeRc = { 0, 0, 0, 0 };

/* 画右上角的月亮 / 太阳按钮 */
static void draw_theme_btn(HDC dc, int W)
{
    RECT b = { W - 308, 18, W - 272, 46 };
    int hov = (g_hover == -2);
    int cx = (b.left + b.right) / 2, cy = (b.top + b.bottom) / 2;

    fill_round(dc, b, 9, hov ? C_SBBD : C_SBBG, hov ? C_ACCENT : C_SBBD);
    g_themeRc = b;

    if (g_dark) {                     /* 太阳 */
        HBRUSH br = CreateSolidBrush(RGB(251, 191, 36));
        HGDIOBJ ob = SelectObject(dc, br);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, cx - 5, cy - 5, cx + 6, cy + 6);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
        {
            HPEN p = CreatePen(PS_SOLID, 1, RGB(251, 191, 36));
            HGDIOBJ o = SelectObject(dc, p);
            MoveToEx(dc, cx, cy - 10, NULL); LineTo(dc, cx, cy - 8);
            MoveToEx(dc, cx, cy + 9, NULL);  LineTo(dc, cx, cy + 11);
            MoveToEx(dc, cx - 10, cy, NULL); LineTo(dc, cx - 8, cy);
            MoveToEx(dc, cx + 9, cy, NULL);  LineTo(dc, cx + 11, cy);
            MoveToEx(dc, cx - 8, cy - 8, NULL); LineTo(dc, cx - 6, cy - 6);
            MoveToEx(dc, cx + 7, cy + 7, NULL); LineTo(dc, cx + 9, cy + 9);
            MoveToEx(dc, cx + 7, cy - 7, NULL); LineTo(dc, cx + 9, cy - 9);
            MoveToEx(dc, cx - 8, cy + 8, NULL); LineTo(dc, cx - 6, cy + 6);
            SelectObject(dc, o);
            DeleteObject(p);
        }
    } else {                          /* 月亮 */
        HBRUSH br = CreateSolidBrush(RGB(226, 232, 240));
        HGDIOBJ ob = SelectObject(dc, br);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, cx - 7, cy - 7, cx + 7, cy + 7);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(br);
        {
            HBRUSH bk = CreateSolidBrush(hov ? C_SBBD : C_SBBG);
            HGDIOBJ ob2 = SelectObject(dc, bk);
            HGDIOBJ op2 = SelectObject(dc, GetStockObject(NULL_PEN));
            Ellipse(dc, cx - 2, cy - 9, cx + 11, cy + 4);
            SelectObject(dc, ob2);
            SelectObject(dc, op2);
            DeleteObject(bk);
        }
    }
}

/* 画深色标题栏：产品名、搜索框、主题按钮、日期 */
static void draw_header(HDC dc, int W)
{
    RECT r = { 0, 0, W, HEAD_H }, t;
    wchar_t buf[160];
    SYSTEMTIME st;
    static const wchar_t *wd[] = { L"日", L"一", L"二", L"三", L"四", L"五", L"六" };

    fill_rect(dc, r, C_HEADBG);

    t.left = 24; t.top = 8; t.right = 560; t.bottom = 36;
    draw_text(dc, L"待办任务管理器  v2.0", t, RGB(255,255,255), g_fHero,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    t.left = 26; t.top = 36; t.right = 700; t.bottom = 58;
    draw_text(dc, L"数据结构课程设计 · 双向链表 + 哈希索引 + 大顶堆", t, RGB(148,163,184),
              g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    GetLocalTime(&st);
    swprintf(buf, 160, L"%04d 年 %02d 月 %02d 日  星期%s", st.wYear, st.wMonth, st.wDay, wd[st.wDayOfWeek]);
    t.left = W - 340; t.top = 20; t.right = W - 24; t.bottom = 44;
    draw_text(dc, buf, t, RGB(203,213,225), g_fUI, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    draw_theme_btn(dc, W);

    /* 搜索框：外框自绘，里面是一个真正 EDIT 控件（支持中文输入法、选择、粘贴） */
    {
        RECT box = { SB_X, SB_Y, SB_X + SB_W, SB_Y + SB_H };
        COLORREF bd = g_focusSearch ? C_ACCENT : C_SBBD;
        fill_round(dc, box, 9, C_SBBG, bd);

        /* 放大镜图标 */
        {
            HPEN p = CreatePen(PS_SOLID, 2, g_focusSearch ? C_ACCENT : C_FAINT);
            HGDIOBJ op = SelectObject(dc, p);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            int cx = SB_X + 18, cy = SB_Y + SB_H / 2 - 1;
            Ellipse(dc, cx - 5, cy - 5, cx + 4, cy + 4);
            MoveToEx(dc, cx + 3, cy + 3, NULL);
            LineTo(dc, cx + 8, cy + 8);
            SelectObject(dc, ob);
            SelectObject(dc, op);
            DeleteObject(p);
        }

        if (g_search[0]) {
            RECT xr = { SB_X + SB_W - 30, SB_Y + 2, SB_X + SB_W - 8, SB_Y + SB_H - 2 };
            draw_text(dc, L"✕", xr, C_FAINT, g_fSmall,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        /* 输入区：占位提示 / 已输入文字 / 闪烁光标，全部自己画 */
        {
            RECT tr = { SB_X + 34, SB_Y + 2, SB_X + SB_W - 34, SB_Y + SB_H - 2 };
            if (g_search[0]) {
                draw_text(dc, g_search, tr, C_SBTXT, g_fUI,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
            } else {
                draw_text(dc, L"搜索标题 / 标签 / 备注", tr, C_SBPH, g_fUI,
                          DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            }
            if (g_focusSearch && g_caretOn) {
                int cw = text_w(dc, g_search, g_fUI);
                RECT cr = { SB_X + 34 + cw, SB_Y + 9, SB_X + 35 + cw, SB_Y + SB_H - 9 };
                int x0 = cr.left;
                if (x0 > SB_X + SB_W - 34) x0 = SB_X + SB_W - 34;
                fill_rect(dc, (RECT){ x0, SB_Y + 9, x0 + 1, SB_Y + SB_H - 9 }, C_ACCENT);
            }
        }
    }
}

/* 画工具条上的全部按钮 */
static void draw_toolbar(HDC dc)
{
    layout_buttons();
    for (int i = 0; i < g_btnN; i++) {
        int id = g_btns[i].id;
        RECT r = g_btns[i].rc;
        COLORREF bg = C_CARD, bd = C_BORDER, fg = C_TEXT;
        const wchar_t *label = g_btns[i].label;
        int enabled = btn_enabled(id);

        if (id == 1) { bg = C_ACCENT; bd = C_ACCENT; fg = RGB(255,255,255); }
        if (id == 17 || id == 18) fg = C_MUTED;
        if (!enabled) { bg = C_DISBG; bd = C_BORDER; fg = C_FAINT; }
        else if (g_pressed == id) { bg = C_PRESS; }
        else if (g_hover == id) {
            if (id == 1) bg = C_ACCENT_D;
            else bg = C_HOVER;
        }

        fill_round(dc, r, 8, bg, bd);
        draw_text(dc, label, r, fg, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }
}

static const wchar_t *prio_text(int p);

/* 画一个小标签（自带 ✕ 单独关闭）：返回值是下一个标签的起始 x */
static RECT g_clearRc = { 0, 0, 0, 0 };   /* 「✕ 清除全部」的点击区域 */
static RECT g_parentRc = { 0, 0, 0, 0 };  /* 详情里「父任务」行的点击区域 */
static RECT g_chipX[8];                   /* 每个标签里 ✕ 的点击区域 */
static int  g_chipFid[8];                 /* 1 状态 2 优先级 3 日期 4 标签 */
static int  g_chipXN = 0;

/* 画一个筛选条件胶囊（带 ✕） */
static int draw_chip(HDC dc, int x, int y, int h, const wchar_t *k, const wchar_t *v, int fid)
{
    wchar_t buf[96];
    int w, tw;
    RECT r, tr, xr;

    swprintf(buf, 96, L"%ls：%ls", k, v);
    tw = (int)wcslen(buf) * 12;
    w = tw + 44;
    r.left = x; r.top = y; r.right = x + w; r.bottom = y + h;
    fill_round(dc, r, h / 2, C_ACCENT_BG, C_CHIPBD);

    tr.left = x + 10; tr.top = y; tr.right = x + 10 + tw; tr.bottom = y + h;
    draw_text(dc, buf, tr, C_ACCENT_D, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    xr.left = x + w - 26; xr.top = y; xr.right = x + w - 4; xr.bottom = y + h;
    draw_text(dc, L"✕", xr, C_CHIPX, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

    if (g_chipXN < 8) {
        g_chipX[g_chipXN] = xr;
        g_chipFid[g_chipXN] = fid;
        g_chipXN++;
    }
    return x + w + 8;
}

/* 画表头下方的条件胶囊与“清除全部筛选” */
static void draw_filter_chips(HDC dc)
{
    int y = CARD_Y + 9, h = 26, x = CARD_X + 16;
    wchar_t buf[64];
    int any = 0;

    g_chipXN = 0;

    if (g_filter) {
        const wchar_t *t = (g_filter == 1) ? L"未完成" : (g_filter == 2 ? L"已完成" : L"已过期");
        x = draw_chip(dc, x, y, h, L"状态", t, 1);
        any = 1;
    }
    if (g_prioFilter) {
        x = draw_chip(dc, x, y, h, L"优先级", prio_text(g_prioFilter), 2);
        any = 1;
    }
    if (g_monthY) {
        if (g_monthM) swprintf(buf, 64, L"%d年%d月", g_monthY, g_monthM);
        else          swprintf(buf, 64, L"%d年", g_monthY);
        x = draw_chip(dc, x, y, h, L"截止", buf, 3);
        any = 1;
    }
    if (g_tagFilter >= 0) {
        wchar_t tags[64][TAG_LEN];
        int n = collect_tags(tags, 64);
        if (g_tagFilter < n) x = draw_chip(dc, x, y, h, L"标签", tags[g_tagFilter], 4);
        any = 1;
    }

    if (any) {
        RECT r = { x + 2, y, x + 70, y + h };
        draw_text(dc, L"✕ 清除", r, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        g_clearRc = r;
    } else {
        g_clearRc.left = g_clearRc.right = 0;
        RECT r = { x, y, CARD_X + 560, y + h };
        draw_text(dc, L"全部任务 · 点「状态/优先级/截止/标签」表头可分别筛选",
                  r, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }
}

/* 优先级对应的颜色 */
static COLORREF prio_color(int p)
{
    switch (p) {
    case 5: return C_RED;
    case 4: return C_AMBER;
    case 3: return C_PRIO3;
    case 2: return C_MUTED;
    default: return C_FAINT;
    }
}

/* 优先级文字（1 很低 … 5 紧急） */
static const wchar_t *prio_text(int p)
{
    switch (p) {
    case 5: return L"紧急";
    case 4: return L"高";
    case 3: return L"中";
    case 2: return L"低";
    default: return L"很低";
    }
}

/* 重复方式的文字（每天 / 每周） */
static const wchar_t *repeat_text(int r)
{
    switch (r) {
    case 1: return L"每天";
    case 2: return L"每周";
    default: return L"";
    }
}

/* 第 i 行的高度（分组头 28，任务行 36） */
static int row_height(int i)
{
    return (i >= 0 && i < g_rowN && g_rows[i].type == 1) ? GRP_H : ROW_H;
}

/* 坐标落在第几行，未命中返回 -1 */
static int row_at(int x, int y)
{
    int yy = ROWS_TOP;
    if (x < CARD_X || x >= CARD_R) return -1;
    if (y < ROWS_TOP || y >= CARD_B) return -1;
    for (int i = g_scroll; i < g_rowN; i++) {
        int h = row_height(i);
        if (y >= yy && y < yy + h) return i;
        yy += h;
        if (yy > CARD_B) break;
    }
    return -1;
}

/* 画时间分组的灰色分组条 */
static void draw_group_header(HDC dc, int y, int group)
{
    RECT r = { CARD_X + 1, y, CARD_R - 1, y + GRP_H };
    RECT t = r;
    wchar_t buf[128];
    int cnt = 0;

    for (int i = 0; i < g_rowN; i++)
        if (g_rows[i].type == 0 && g_rows[i].group == group) cnt++;

    fill_rect(dc, r, C_GRP_BG);
    hline(dc, CARD_X + 8, CARD_R - 8, r.bottom - 1, C_BORDER);

    t.left += 18; t.top += 2;
    swprintf(buf, 128, L"%s  ·  %d 条", group_name(group), cnt);
    draw_text(dc, buf, t, group == 0 ? C_RED : C_MUTED, g_fSmall,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
}

/* 子任务在同父兄弟中的序号（即 1.1 里的第二个 1） */
static int child_ordinal(const Task *t)
{
    int n = 0;
    if (!t->parentId) return 0;
    for (Task *q = g_list.head; q; q = q->next)
        if (q->parentId == t->parentId && q->id < t->id) n++;
    return n + 1;
}

/* 画一整行任务：ID、状态、优先级、日期、标题、标签、备注 */
static void draw_task_row(HDC dc, int idx, int y)
{
    Task *t = g_rows[idx].t;
    RECT row = { CARD_X, y, CARD_R, y + ROW_H };
    RECT c;
    wchar_t buf[192];
    int selected = (idx == g_sel);
    int overdue = is_overdue(t);
    int isChild = (t->parentId != 0);
    int kidDone = 0, kidTotal = 0;

    if (t->sel)                fill_rect(dc, row, C_MULTI);
    else if (selected)         fill_rect(dc, row, C_ACCENT_BG);
    else if (idx == g_hoverRow) fill_rect(dc, row, C_HOVER);
    else if (idx % 2)          fill_rect(dc, row, C_ROW_ALT);

    /* 鼠标悬停：行底变浅 + 左侧一道细色条，未选中也有明确反馈 */
    if (idx == g_hoverRow && !selected && !t->sel && !isChild) {
        RECT hb = { CARD_X + 1, y + 4, CARD_X + 4, y + ROW_H - 4 };
        fill_rect(dc, hb, C_ACCENT);
    }

    if (selected) {
        RECT bar = { CARD_X, y + 2, CARD_X + 3, y + ROW_H - 2 };
        fill_rect(dc, bar, C_ACCENT);
    }
    if (isChild) {
        RECT bar = { CARD_X + 3, y + 2, CARD_X + 5, y + ROW_H - 2 };
        fill_rect(dc, bar, C_INDENT);
    }

    hline(dc, CARD_X + 8, CARD_R - 8, y + ROW_H - 1, C_LINE);

    /* ID / 勾选标记：子任务显示 “父ID.序号”（如 1.2），与父任务 ID 区分开 */
    c.left = CARD_X + 16; c.top = y; c.right = CARD_X + 58; c.bottom = y + ROW_H;
    if (t->sel) {
        draw_text(dc, L"✓", c, C_GREEN, g_fUI, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        c.left += 18;
    }
    if (isChild) swprintf(buf, 192, L"%d.%d", t->parentId, child_ordinal(t));
    else         swprintf(buf, 192, L"%d", t->id);
    draw_text(dc, buf, c, isChild ? C_MUTED : C_FAINT, g_fSmall,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 状态胶囊 */
    {
        RECT pill = { CARD_X + 72, y + 7, CARD_X + 72 + 56, y + ROW_H - 7 };
        COLORREF bg, fg;
        if (t->isFinish)  { bg = C_FINBG; fg = C_MUTED; }
        else if (overdue) { bg = C_RED_BG; fg = C_RED; }
        else              { bg = C_ACCENT_BG; fg = C_ACCENT_D; }
        fill_round(dc, pill, 11, bg, bg);
        draw_text(dc, t->isFinish ? L"已完成" : L"未完成", pill, fg, g_fSmall,
                  DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 优先级 */
    {
        int cx = CARD_X + 146, cy = y + ROW_H / 2;
        HBRUSH b = CreateSolidBrush(prio_color(t->priority));
        HGDIOBJ ob = SelectObject(dc, b);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, cx - 3, cy - 3, cx + 4, cy + 4);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(b);

        c.left = cx + 9; c.top = y; c.right = CARD_X + 240; c.bottom = y + ROW_H;
        swprintf(buf, 192, L"%d %s", t->priority, prio_text(t->priority));
        draw_text(dc, buf, c, t->isFinish ? C_FAINT : prio_color(t->priority), g_fSmall,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    /* 截止日期 */
    c.left = CARD_X + 248; c.top = y; c.right = CARD_X + 348; c.bottom = y + ROW_H;
    swprintf(buf, 192, L"%04d-%02d-%02d", t->year, t->mon, t->day);
    draw_text(dc, buf, c, (overdue ? C_RED : (t->isFinish ? C_FAINT : C_MUTED)), g_fSmall,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    /* 标题（统一左边界 + 折叠三角 + 子任务迷你进度条 + 重复标记）；所有行标题左边缘严格对齐 */
    {
        int left = CARD_X + 374;          /* 左侧 352~372 留给折叠三角 */
        int right = COL_TITLE_R;
        int badgeW = 40, badgeGap = 8, tw, reserve = 0;
        if (isChild) left += 14;                       /* 子任务标题额外缩进，层级一眼可见 */
        child_counts(t->id, &kidDone, &kidTotal);      /* 先算出子任务进度，供进度条使用 */

        swprintf(buf, 192, L"%s", t->title);
        tw = text_w(dc, buf, g_fUI);
        /* 只有标题长到会压住进度条时才在右边让位，标题短就不白占地方 */
        if (kidTotal > 0 && left + tw + 8 + 76 > COL_TITLE_R) reserve = 82;
        right -= reserve;
        if (t->repeat) right -= (badgeW + badgeGap);   /* 再给重复胶囊留位 */

        /* 折叠三角：只有带子任务的父任务才有 */
        if (kidTotal > 0) {
            int cx = CARD_X + 352, cy = y + ROW_H / 2;
            draw_caret_fold(dc, cx, cy, !t->folded, t->folded ? C_FAINT : C_MUTED);
        }

        c.left = left; c.top = y; c.right = right; c.bottom = y + ROW_H;
        draw_text(dc, buf, c, t->isFinish ? C_FAINT : C_TEXT, g_fUI,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

        if (tw > right - left) tw = right - left;
        if (tw < 0) tw = 0;
        {
            /* 子任务迷你进度条：紧跟在标题右侧，空间不够才贴到标题列右端 */
            if (kidTotal > 0) {
                int bx = left + tw + 8;
                if (bx + 76 > COL_TITLE_R) bx = COL_TITLE_R - 78;
                RECT bar = { bx, y + ROW_H / 2 - 2, bx + 34, y + ROW_H / 2 + 2 };
                int w = (34 * kidDone / kidTotal);
                fill_round(dc, bar, 2, C_BARBG, C_BARBG);
                if (w > 2) {
                    RECT fill = { bar.left, bar.top, bar.left + w, bar.bottom };
                    fill_round(dc, fill, 2, kidDone >= kidTotal ? C_GREEN : C_ACCENT, 
                               kidDone >= kidTotal ? C_GREEN : C_ACCENT);
                }
                swprintf(buf, 192, L"%d/%d", kidDone, kidTotal);
                {
                    RECT nr = { bx + 40, y, bx + 76, y + ROW_H };
                    draw_text(dc, buf, nr, C_FAINT, g_fSmall,
                              DT_LEFT | DT_VCENTER | DT_SINGLELINE);
                }
            }
            /* 子任务行标出归属的父任务（ID 平铺排序时尤其有用） */
            if (isChild) {
                RECT pr = { COL_TITLE_R - 88, y, COL_TITLE_R, y + ROW_H };
                swprintf(buf, 192, L"#%d", t->parentId);
                draw_text(dc, buf, pr, C_FAINT, g_fSmall,
                          DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            }
        }

        if (t->repeat) {
            COLORREF bg = C_REPBG, fg = C_AMBER;
            RECT rr = { right + badgeGap, y + 9, right + badgeGap + badgeW, y + ROW_H - 9 };
            fill_round(dc, rr, 9, bg, bg);
            draw_text(dc, repeat_text(t->repeat), rr, fg, g_fSmall,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    /* 标签 */
    c.left = COL_TAG_L; c.top = y; c.right = COL_TAG_R; c.bottom = y + ROW_H;
    if (t->tag[0]) {
        RECT tr = { c.left, y + 8, c.left + 62, y + ROW_H - 8 };
        COLORREF bg = C_TAGBG, fg = C_MUTED;
        fill_round(dc, tr, 9, bg, bg);
        draw_text(dc, t->tag, tr, fg, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    }

    /* 备注 */
    c.left = COL_REM_L; c.top = y; c.right = CARD_R - 14; c.bottom = y + ROW_H;
    draw_text(dc, t->remark, c, C_FAINT, g_fSmall,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
}

/* 画表头、可见任务行与右侧滚动条 */
static void draw_table(HDC dc)
{
    RECT card = { CARD_X, CARD_Y, CARD_R, CARD_B };
    RECT t;
    wchar_t buf[160];
    int y = ROWS_TOP;
    int i;

    fill_round(dc, card, 10, C_CARD, C_BORDER);

    /* 卡片头部：各列筛选标签 + 排序名称 + 条数 */
    draw_filter_chips(dc);

    {
        int taskCount = 0;
        for (int k = 0; k < g_rowN; k++) if (g_rows[k].type == 0) taskCount++;
        swprintf(buf, 160, L"%s · 共 %d 条", sort_name(), taskCount);
    }
    t.left = CARD_R - 320; t.top = CARD_Y + 12; t.right = CARD_R - 18; t.bottom = CARD_Y + 34;
    draw_text(dc, buf, t, C_MUTED, g_fSmall, DT_RIGHT | DT_VCENTER | DT_SINGLELINE);

    /* 表头 */
    {
        RECT hr = { CARD_X, CARD_Y + 44, CARD_R, CARD_Y + 44 + HEADROW_H };
        int hy = hr.top;
        fill_rect(dc, hr, C_THBG);
        hline(dc, CARD_X + 8, CARD_R - 8, hr.bottom - 1, C_BORDER);

        t.top = hy; t.bottom = hr.bottom;
        /* ID 列：整格可点，点一下在正序 / 倒序之间切换；箭头深浅只表示当前是哪种 */
        t.left = CARD_X + 16; t.right = CARD_X + 40;
        draw_text(dc, L"ID", t, g_idSort ? C_ACCENT_D : C_MUTED, g_fSmall,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        {
            int cx = CARD_X + 38, cy = hy + HEADROW_H / 2;
            COLORREF on = C_ACCENT_D, off = C_CARET_OFF;
            draw_tri(dc, cx, cy - 5, -1, g_idSort == 1 ? on : off);
            draw_tri(dc, cx, cy + 5, 1, g_idSort == 2 ? on : off);
        }
        t.left = CARD_X + 72; t.right = CARD_X + 134;
        draw_text(dc, L"状态", t, (g_hoverCol == 1 || g_filter) ? C_ACCENT_D : C_MUTED, g_fSmall,
                  DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_caret(dc, CARD_X + 106, hy + HEADROW_H / 2,
                   (g_hoverCol == 1 || g_filter) ? C_ACCENT_D : C_FAINT);

        t.left = CARD_X + 146; t.right = CARD_X + 240;
        draw_text(dc, L"优先级", t, (g_hoverCol == 2 || g_prioFilter) ? C_ACCENT_D : C_MUTED,
                  g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_caret(dc, CARD_X + 196, hy + HEADROW_H / 2,
                   (g_hoverCol == 2 || g_prioFilter) ? C_ACCENT_D : C_FAINT);

        t.left = CARD_X + 248; t.right = CARD_X + 348;
        draw_text(dc, L"截止日期", t, (g_hoverCol == 3 || g_monthY) ? C_ACCENT_D : C_MUTED,
                  g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_caret(dc, CARD_X + 308, hy + HEADROW_H / 2,
                   (g_hoverCol == 3 || g_monthY) ? C_ACCENT_D : C_FAINT);

        t.left = CARD_X + 374; t.right = COL_TITLE_R;
        draw_text(dc, L"标题", t, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        t.left = COL_TAG_L; t.right = COL_TAG_R;
        draw_text(dc, L"标签", t, (g_hoverCol == 4 || g_tagFilter >= 0) ? C_ACCENT_D : C_MUTED,
                  g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
        draw_caret(dc, COL_TAG_L + 32, hy + HEADROW_H / 2,
                   (g_hoverCol == 4 || g_tagFilter >= 0) ? C_ACCENT_D : C_FAINT);
        t.left = COL_REM_L; t.right = CARD_R - 14;
        draw_text(dc, L"备注", t, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    }

    /* 虚拟列表：只绘制落在可视区域内的行 */
    g_visibleRows = 0;
    for (i = g_scroll; i < g_rowN; i++) {
        int h = row_height(i);
        if (y + h > CARD_B) break;
        if (g_rows[i].type == 1) draw_group_header(dc, y, g_rows[i].group);
        else                     draw_task_row(dc, i, y);
        y += h;
        g_visibleRows++;
    }

        if (g_rowN == 0) {
        int cx = (CARD_X + CARD_R) / 2;
        int cy = ROWS_TOP + 96;
        int filtered = (g_list.count > 0 &&
                        (g_search[0] || g_filter || g_prioFilter || g_monthY || g_tagFilter >= 0));
        RECT tr, sr;

        /* 底圆 + 简笔「清单」图标 */
        {
            RECT c0 = { cx - 32, cy - 32, cx + 32, cy + 32 };
            HPEN bp = CreatePen(PS_SOLID, 1, C_BORDER);
            HBRUSH bb = CreateSolidBrush(C_HOVER);
            HGDIOBJ op = SelectObject(dc, bp), ob = SelectObject(dc, bb);
            Ellipse(dc, c0.left, c0.top, c0.right, c0.bottom);
            SelectObject(dc, op); SelectObject(dc, ob);
            DeleteObject(bp); DeleteObject(bb);
        }
        {
            HPEN p = CreatePen(PS_SOLID, 2, C_FAINT);
            HGDIOBJ op = SelectObject(dc, p);
            HGDIOBJ ob = SelectObject(dc, GetStockObject(NULL_BRUSH));
            RoundRect(dc, cx - 11, cy - 14, cx + 11, cy + 14, 6, 6);   /* 纸面 */
            MoveToEx(dc, cx - 5, cy - 19, NULL); LineTo(dc, cx + 5, cy - 19);  /* 夹子 */
            SelectObject(dc, ob); SelectObject(dc, op);
            DeleteObject(p);
            {
                HPEN p2 = CreatePen(PS_SOLID, 2, filtered ? C_AMBER : C_ACCENT);
                HGDIOBJ o2 = SelectObject(dc, p2);
                if (filtered) {
                    int i;
                    for (i = 0; i < 3; i++) {
                        MoveToEx(dc, cx - 6, cy - 6 + i * 6, NULL);
                        LineTo(dc, cx + 2, cy - 6 + i * 6);
                    }
                    MoveToEx(dc, cx + 4, cy + 1, NULL);
                    LineTo(dc, cx + 7, cy + 4);
                    LineTo(dc, cx + 12, cy - 3);
                } else {
                    int i;
                    for (i = 0; i < 3; i++) {
                        MoveToEx(dc, cx - 6, cy - 6 + i * 6, NULL);
                        LineTo(dc, cx + 6, cy - 6 + i * 6);
                    }
                }
                SelectObject(dc, o2);
                DeleteObject(p2);
            }
        }

        tr.left = CARD_X; tr.right = CARD_R;
        tr.top = cy + 44; tr.bottom = cy + 68;
        sr = tr; sr.top = cy + 70; sr.bottom = cy + 94;

        if (filtered) {
            draw_text(dc, L"没有符合条件的任务", tr, C_MUTED, g_fH2,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            draw_text(dc, L"试试点上面的标签 ✕ 逐个清空条件，或按 Esc 清空搜索、F5 刷新",
                      sr, C_MUTED, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        } else {
            draw_text(dc, L"这里还没有任务", tr, C_MUTED, g_fH2,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            draw_text(dc, L"点左上角「＋ 新增」或按 Insert，创建第一条待办",
                      sr, C_MUTED, g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    /* 滚动条 */
    if (g_rowN > g_visibleRows && g_visibleRows > 0) {
        RECT track = { CARD_R - 9, ROWS_TOP + 4, CARD_R - 5, CARD_B - 6 };
        int h = track.bottom - track.top;
        int thumbH = h * g_visibleRows / g_rowN;
        int maxScroll = g_rowN - g_visibleRows;
        int top;
        if (thumbH < 24) thumbH = 24;
        top = track.top + (int)((h - thumbH) * (maxScroll ? (double)g_scroll / maxScroll : 0));
        fill_round(dc, track, 4, C_TRACK, C_TRACK);
        {
            RECT th = { track.left, top, track.right, top + thumbH };
            fill_round(dc, th, 4, C_THUMB, C_THUMB);
        }
    }
}

/* 画右侧“任务详情”卡片 */
static void draw_details(HDC dc)
{
    RECT card = { PANEL_X, CARD_Y, PANEL_R, CARD_Y + 282 };
    RECT t;
    Task *s = cur_task();
    wchar_t buf[256];

    fill_round(dc, card, 10, C_CARD, C_BORDER);

    t.left = PANEL_X + 18; t.top = CARD_Y + 14; t.right = PANEL_R - 18; t.bottom = CARD_Y + 38;
    draw_text(dc, L"任务详情", t, C_TEXT, g_fH2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
    hline(dc, PANEL_X + 18, PANEL_R - 18, CARD_Y + 44, C_LINE);

    if (!s) {
        RECT e = { PANEL_X + 18, CARD_Y + 60, PANEL_R - 18, CARD_Y + 130 };
        draw_text(dc, L"在左侧列表中选择一个任务\n即可查看详细信息", e, C_FAINT, g_fUI,
                  DT_LEFT | DT_TOP | DT_WORDBREAK);
        return;
    }

    /* 标题 */
    t.left = PANEL_X + 18; t.top = CARD_Y + 52; t.right = PANEL_R - 18; t.bottom = CARD_Y + 100;
    draw_text(dc, s->title, t, C_TEXT, g_fH2, DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);

    /* 状态胶囊 + 标签 */
    {
        RECT pill = { PANEL_X + 18, CARD_Y + 104, PANEL_X + 88, CARD_Y + 128 };
        COLORREF bg, fg;
        int od = is_overdue(s);
        if (s->isFinish) { bg = C_FINBG; fg = C_MUTED; }
        else if (od)     { bg = C_RED_BG; fg = C_RED; }
        else             { bg = C_GREEN_BG; fg = C_GREEN; }
        fill_round(dc, pill, 12, bg, bg);
        draw_text(dc, s->isFinish ? L"已完成" : (od ? L"已过期" : L"进行中"), pill, fg,
                  g_fSmall, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

        if (s->tag[0]) {
            RECT tr = { PANEL_X + 96, CARD_Y + 104, PANEL_X + 168, CARD_Y + 128 };
            fill_round(dc, tr, 12, C_TAGBG, C_TAGBG);
            draw_text(dc, s->tag, tr, C_MUTED, g_fSmall,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        if (s->repeat) {
            RECT tr = { PANEL_X + 176, CARD_Y + 104, PANEL_X + 240, CARD_Y + 128 };
            fill_round(dc, tr, 12, C_REPBG, C_REPBG);
            draw_text(dc, repeat_text(s->repeat), tr, C_AMBER, g_fSmall,
                      DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
    }

    /* 信息行 */
    {
        int y = CARD_Y + 138;
        const wchar_t *labels[4] = { L"优先级", L"截止日期", L"剩余", L"子任务" };
        wchar_t vals[4][64];
        int od, gap, dy, dm, dd, kd, kt;

        swprintf(vals[0], 64, L"%d 级 · %s", s->priority, prio_text(s->priority));
        swprintf(vals[1], 64, L"%04d-%02d-%02d", s->year, s->mon, s->day);
        today(&dy, &dm, &dd);
        gap = days_between(s->year, s->mon, s->day, dy, dm, dd);
        od = (gap < 0);
        if (s->isFinish) swprintf(vals[2], 64, L"—");
        else if (od)     swprintf(vals[2], 64, L"已超期 %d 天", -gap);
        else             swprintf(vals[2], 64, L"还有 %d 天", gap);

        child_counts(s->id, &kd, &kt);
        if (kt) swprintf(vals[3], 64, L"%d / %d 已完成", kd, kt);
        else    swprintf(vals[3], 64, L"无");

        /* 子任务：第 4 行改成「父任务」并显示归属，点这一行可跳到父任务 */
        g_parentRc.left = g_parentRc.right = 0;
        if (s->parentId) {
            Task *p = hash_get(s->parentId);
            labels[3] = L"父任务";
            if (p) swprintf(vals[3], 64, L"#%d %s", p->id, p->title);
            else   swprintf(vals[3], 64, L"#%d", s->parentId);
            g_parentRc.left = PANEL_X + 18;
            g_parentRc.top = CARD_Y + 138 + 24 * 3;
            g_parentRc.right = PANEL_R - 18;
            g_parentRc.bottom = g_parentRc.top + 24;
        }

        for (int i = 0; i < 4; i++) {
            RECT lr = { PANEL_X + 18, y, PANEL_X + 90, y + 24 };
            RECT vr = { PANEL_X + 96, y, PANEL_R - 18, y + 24 };
            COLORREF vc = C_TEXT;
            draw_text(dc, labels[i], lr, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (i == 0) vc = s->isFinish ? C_FAINT : prio_color(s->priority);
            if (i == 1) vc = od ? C_RED : C_TEXT;
            if (i == 2) vc = (od && !s->isFinish) ? C_RED : (s->isFinish ? C_FAINT : C_GREEN);
            if (i == 3 && s->parentId) vc = C_ACCENT_D;   /* 父任务用主色，暗示可点 */
            draw_text(dc, vals[i], vr, vc, g_fSmall,
                      (i == 3 && s->parentId) ? (DT_RIGHT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS)
                                              : (DT_RIGHT | DT_VCENTER | DT_SINGLELINE));
            y += 24;
        }
    }

    hline(dc, PANEL_X + 18, PANEL_R - 18, CARD_Y + 230, C_LINE);

    t.left = PANEL_X + 18; t.top = CARD_Y + 236; t.right = PANEL_R - 18; t.bottom = CARD_Y + 256;
    draw_text(dc, L"备注", t, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    t.top = CARD_Y + 256; t.bottom = CARD_Y + 280;
    swprintf(buf, 256, L"%s", s->remark[0] ? s->remark : L"（无）");
    draw_text(dc, buf, t, s->remark[0] ? C_TEXT : C_FAINT, g_fSmall,
              DT_LEFT | DT_TOP | DT_WORDBREAK | DT_END_ELLIPSIS);
}

/* 画右侧“数据统计”卡片 */
static void draw_stats(HDC dc)
{
    RECT card;
    RECT t;
    wchar_t buf[128];
    int total = g_list.count, done = 0, undone = 0, overdue = 0, repeatN = 0, childN = 0;
    double ratio;
    int top = CARD_Y + 290, bot = CARD_B;

    /* 卡片只包住内容（约 250），窗口再高也不跟着拉长留出大片空白 */
    if (bot > top + 250) bot = top + 250;
    if (bot < top + 210) bot = top + 210;
    card.left = PANEL_X; card.top = top; card.right = PANEL_R; card.bottom = bot;

    for (Task *p = g_list.head; p; p = p->next) {
        if (p->isFinish) done++;
        else { undone++; if (is_overdue(p)) overdue++; }
        if (p->repeat) repeatN++;
        if (p->parentId) childN++;
    }
    ratio = total ? (double)done / total : 0;

    fill_round(dc, card, 10, C_CARD, C_BORDER);

    t.left = PANEL_X + 18; t.top = CARD_Y + 300; t.right = PANEL_R - 18; t.bottom = CARD_Y + 322;
    draw_text(dc, L"数据统计", t, C_TEXT, g_fH2, DT_LEFT | DT_VCENTER | DT_SINGLELINE);

    {
        int y = CARD_Y + 330;
        const wchar_t *labels[6] = { L"任务总数", L"未完成", L"已完成", L"已过期", L"今天到期", L"重复/子任务" };
        COLORREF cs[6] = { C_TEXT, C_ACCENT_D, C_GREEN, C_RED, C_AMBER, C_MUTED };
        int todayN = 0, dy2, dm2, dd2;

        today(&dy2, &dm2, &dd2);
        for (Task *p = g_list.head; p; p = p->next)
            if (!p->isFinish && p->year == dy2 && p->mon == dm2 && p->day == dd2) todayN++;

        for (int i = 0; i < 6; i++) {
            RECT lr = { PANEL_X + 18, y, PANEL_X + 120, y + 22 };
            RECT vr = { PANEL_X + 120, y, PANEL_R - 18, y + 22 };
            draw_text(dc, labels[i], lr, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            if (i == 5)      swprintf(buf, 128, L"%d / %d", repeatN, childN);
            else if (i == 0) swprintf(buf, 128, L"%d", total);
            else if (i == 1) swprintf(buf, 128, L"%d", undone);
            else if (i == 2) swprintf(buf, 128, L"%d", done);
            else if (i == 3) swprintf(buf, 128, L"%d", overdue);
            else             swprintf(buf, 128, L"%d", todayN);
            draw_text(dc, buf, vr, (i == 3 && overdue) ? C_RED : cs[i], g_fSmall,
                      DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
            y += 22;
        }

        {
            int by = y + 30;
            RECT track = { PANEL_X + 18, by, PANEL_R - 18, by + 10 };
            RECT fb = track;
            swprintf(buf, 128, L"完成率 %.0f%%", ratio * 100);
            t.left = PANEL_X + 18; t.top = y + 6; t.right = PANEL_R - 18; t.bottom = y + 28;
            draw_text(dc, buf, t, C_MUTED, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE);
            fill_round(dc, track, 5, C_TRACK, C_TRACK);
            fb.right = track.left + (LONG)((track.right - track.left) * ratio);
            if (fb.right > fb.left) fill_round(dc, fb, 5, C_GREEN, C_GREEN);
        }
    }
}

/* 画底部状态栏：堆顶任务、快捷键提示、命中数 */
static void draw_footer(HDC dc, int W, int H)
{
    wchar_t buf[512], rbuf[96];
    RECT l, m, r;
    Task *top = heap_top();
    int y = CARD_B + 4;

    /* 状态栏：上方一道细分隔线，下面分「堆顶 / 快捷键 / 刷新时间」三段 */
    hline(dc, 20, W - 20, y, C_BORDER);

    /* 第一段：堆顶最紧急（带一个状态圆点） */
    {
        int cx = 27, cy = y + 14;
        HBRUSH b = CreateSolidBrush(top ? C_RED : C_FAINT);
        HGDIOBJ ob = SelectObject(dc, b);
        HGDIOBJ op = SelectObject(dc, GetStockObject(NULL_PEN));
        Ellipse(dc, cx - 3, cy - 3, cx + 4, cy + 4);
        SelectObject(dc, ob);
        SelectObject(dc, op);
        DeleteObject(b);
    }
    l.left = 38; l.top = y + 2; l.right = 470; l.bottom = y + 26;
    if (top)
        swprintf(buf, 512, L"堆顶最紧急  ID %d  %s", top->id, top->title);
    else
        swprintf(buf, 512, L"堆为空，暂时没有待办");
    draw_text(dc, buf, l, top ? C_TEXT : C_FAINT, g_fSmall,
              DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* 第二段：快捷键提示 */
    m.left = 480; m.top = y + 2; m.right = W - 250; m.bottom = y + 26;
    draw_text(dc, L"F3 搜索 · F5 刷新 · 空格 完成 · Delete 删除 · F12 截图 · Ctrl+T 换肤",
              m, C_FAINT, g_fSmall, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);

    /* 第三段：搜索命中数 + 最后刷新时间（右对齐） */
    if (g_search[0]) {
        int n = 0;
        for (int i = 0; i < g_rowN; i++) if (g_rows[i].type == 0) n++;
        swprintf(rbuf, 96, L"搜索命中 %d 条 · %s", n, g_refreshMsg);
    } else {
        swprintf(rbuf, 96, L"%s", g_refreshMsg);
    }
    r.left = W - 250; r.top = y + 2; r.right = W - 20; r.bottom = y + 26;
    draw_text(dc, rbuf, r, g_search[0] ? C_ACCENT_D : C_MUTED, g_fSmall,
              DT_RIGHT | DT_VCENTER | DT_SINGLELINE);
}

/* 一次画完整个界面（供绘制与截图共用） */
static void draw_scene(HDC dc, int W, int H)
{
    RECT rc = { 0, 0, W, H };
    layout_ui(W, H);                 /* 先按当前客户区算一遍布局，再画 */
    fill_rect(dc, rc, C_BG);
    draw_header(dc, W);
    draw_toolbar(dc);
    draw_table(dc);
    draw_details(dc);
    draw_stats(dc);
    draw_footer(dc, W, H);
}

/* F12：把当前界面存成 screenshot.bmp */
static void save_scene_bmp(const wchar_t *path)
{
    RECT rc;
    HDC sdc, mdc, tdc;
    HBITMAP bmp;
    HGDIOBJ old, told;
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    BITMAP bm;
    DWORD size;
    unsigned char *bits;
    FILE *fp;

    GetClientRect(g_hwnd, &rc);
    sdc = GetDC(g_hwnd);
    mdc = CreateCompatibleDC(sdc);
    bmp = CreateCompatibleBitmap(sdc, rc.right, rc.bottom);
    old = SelectObject(mdc, bmp);
    draw_scene(mdc, rc.right, rc.bottom);
    SelectObject(mdc, old);

    GetObjectW(bmp, sizeof bm, &bm);
    size = bm.bmWidthBytes * bm.bmHeight;
    bits = (unsigned char *)malloc(size);
    if (bits) {
        memset(&ih, 0, sizeof ih);
        ih.biSize = sizeof ih;
        ih.biWidth = bm.bmWidth;
        ih.biHeight = bm.bmHeight;
        ih.biPlanes = 1;
        ih.biBitCount = 32;
        ih.biCompression = BI_RGB;
        ih.biSizeImage = size;

        memset(&fh, 0, sizeof fh);
        fh.bfType = 0x4D42;
        fh.bfOffBits = sizeof fh + sizeof ih;
        fh.bfSize = fh.bfOffBits + size;

        tdc = CreateCompatibleDC(sdc);
        told = SelectObject(tdc, bmp);
        GetDIBits(tdc, bmp, 0, bm.bmHeight, bits, (BITMAPINFO *)&ih, DIB_RGB_COLORS);
        SelectObject(tdc, told);
        DeleteDC(tdc);

        fp = _wfopen(path, L"wb");
        if (fp) {
            fwrite(&fh, sizeof fh, 1, fp);
            fwrite(&ih, sizeof ih, 1, fp);
            fwrite(bits, 1, size, fp);
            fclose(fp);
        }
        free(bits);
    }
    DeleteObject(bmp);
    DeleteDC(mdc);
    ReleaseDC(g_hwnd, sdc);
}

/*------------------ 过渡动画：折叠/展开、换肤时 160ms 淡入淡出 ------------------*/
#define ANIM_STEPS 10
static HBITMAP g_animBmp = NULL;    /* 改动前的那一帧 */
static HDC     g_animDC  = NULL;
static int     g_animStep = ANIM_STEPS;

/* 释放动画用的离屏位图 */
static void anim_free(void)
{
    if (g_animDC)  { DeleteDC(g_animDC); g_animDC = NULL; }
    if (g_animBmp) { DeleteObject(g_animBmp); g_animBmp = NULL; }
}

/* 抓当前画面，作为折叠 / 换肤动画的起始帧 */
static void anim_capture(void)
{
    RECT rc;
    HDC sdc;
    HGDIOBJ o;

    GetClientRect(g_hwnd, &rc);
    anim_free();
    if (rc.right <= 0 || rc.bottom <= 0) return;

    sdc = GetDC(g_hwnd);
    g_animDC = CreateCompatibleDC(sdc);
    g_animBmp = CreateCompatibleBitmap(sdc, rc.right, rc.bottom);
    if (g_animDC && g_animBmp) {
        o = SelectObject(g_animDC, g_animBmp);
        draw_scene(g_animDC, rc.right, rc.bottom);
        SelectObject(g_animDC, o);
    } else {
        anim_free();
    }
    ReleaseDC(g_hwnd, sdc);
}

/* 启动 10 帧、约 160ms 的淡入淡出 */
static void anim_start(void)
{
    if (!g_animBmp) return;
    g_animStep = 0;
    SetTimer(g_hwnd, ID_TIMER_A, 16, NULL);
}

/* WM_PAINT 入口：先画到内存位图再一次性贴屏（防闪烁） */
static void paint(HWND hwnd)
{
    PAINTSTRUCT ps;
    HDC hdc = BeginPaint(hwnd, &ps);
    RECT rc;
    HDC mem;
    HBITMAP bmp;
    HGDIOBJ old;

    GetClientRect(hwnd, &rc);
    mem = CreateCompatibleDC(hdc);
    bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
    old = SelectObject(mem, bmp);
    draw_scene(mem, rc.right, rc.bottom);

    /* 动画中：把上一帧叠在新帧上，透明度随帧号线性递减，形成淡入淡出过渡 */
    if (g_animBmp && g_animDC && g_animStep < ANIM_STEPS) {
        BLENDFUNCTION bf;
        bf.BlendOp = AC_SRC_OVER;
        bf.BlendFlags = 0;
        bf.SourceConstantAlpha = (BYTE)(255 - 255 * g_animStep / ANIM_STEPS);
        bf.AlphaFormat = 0;
        AlphaBlend(mem, 0, 0, rc.right, rc.bottom, g_animDC, 0, 0, rc.right, rc.bottom, bf);
    }

    BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
    SelectObject(mem, old);
    DeleteObject(bmp);
    DeleteDC(mem);
    EndPaint(hwnd, &ps);
}





/*==========================================================================
 *  七、新增 / 编辑 对话框
 *  ------------------------------------------------------------------------
 *  自绘对话框的消息处理、控件创建、字段读写与校验
 *==========================================================================*/
/* 对话框状态：g_dlgTask 是“草稿”，点确定后才写回真正的任务 */
static HWND g_dlg = NULL;        /* 对话框窗口 */
static int  g_dlgOK = 0;         /* 用户是否点了确定 */
static Task g_dlgTask;           /* 编辑中的临时任务 */
static int  g_dlgParent = 0;     /* 新建子任务时的父任务 id，0 表示顶层 */
static HWND g_edTitle, g_edDate, g_edRemark, g_cbPrio, g_cbTag, g_cbRepeat;
                                 /* 标题、日期、备注输入框 + 优先级、标签、重复下拉框 */

#define ID_ED_TITLE   1001
#define ID_CB_TAG     1002
#define ID_CB_PRIO    1003
#define ID_ED_DATE    1004
#define ID_CB_REPEAT  1005
#define ID_ED_REMARK  1006

/* 解析 2026-12-10 这种格式的日期输入 */
static int parse_date_w(const wchar_t *s, int *y, int *m, int *d)
{
    int a, b, c, n = swscanf(s, L"%d-%d-%d", &a, &b, &c);
    if (n != 3) return 0;
    if (!date_valid(a, b, c)) return 0;
    *y = a; *m = b; *d = c;
    return 1;
}

/* 新增 / 修改对话框的消息处理 */
static LRESULT CALLBACK DlgProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDOK: {
            wchar_t title[TITLE_LEN], ds[64], rem[REMARK_LEN], tag[TAG_LEN];
            int y, m, d, idx, pri, rep;
            GetWindowTextW(g_edTitle, title, TITLE_LEN);
            if (title[0] == 0) {
                MessageBoxW(hwnd, L"标题不能为空。", L"提示", MB_ICONWARNING | MB_OK);
                SetFocus(g_edTitle);
                return 0;
            }
            GetWindowTextW(g_edDate, ds, 64);
            if (!parse_date_w(ds, &y, &m, &d)) {
                MessageBoxW(hwnd, L"截止日期格式应为 2026-12-20 这样的写法。", L"提示", MB_ICONWARNING | MB_OK);
                SetFocus(g_edDate);
                return 0;
            }
            GetWindowTextW(g_cbTag, tag, TAG_LEN);
            sanitize_w(tag);
            idx = (int)SendMessageW(g_cbPrio, CB_GETCURSEL, 0, 0);
            pri = (idx >= 0) ? 5 - idx : 3;
            idx = (int)SendMessageW(g_cbRepeat, CB_GETCURSEL, 0, 0);
            rep = (idx >= 0) ? idx : 0;
            GetWindowTextW(g_edRemark, rem, REMARK_LEN);

            sanitize_w(title);
            sanitize_w(rem);
            wcsncpy(g_dlgTask.title, title, TITLE_LEN - 1);
            g_dlgTask.title[TITLE_LEN - 1] = 0;
            wcsncpy(g_dlgTask.remark, rem, REMARK_LEN - 1);
            g_dlgTask.remark[REMARK_LEN - 1] = 0;
            wcsncpy(g_dlgTask.tag, tag, TAG_LEN - 1);
            g_dlgTask.tag[TAG_LEN - 1] = 0;
            g_dlgTask.priority = pri;
            g_dlgTask.repeat = rep;
            g_dlgTask.year = y; g_dlgTask.mon = m; g_dlgTask.day = d;

            g_dlgOK = 1;
            DestroyWindow(hwnd);
            return 0;
        }
        case IDCANCEL:
            g_dlgOK = 0;
            DestroyWindow(hwnd);
            return 0;
        }
        break;

    /* 关窗：销毁窗口，转 WM_DESTROY 收尾 */
    case WM_CLOSE:
        g_dlgOK = 0;
        DestroyWindow(hwnd);
        return 0;

    /* 退出前写快照，然后结束消息循环 */
    case WM_DESTROY:
        g_dlg = NULL;
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

/* 创建一个单行编辑框 */
static HWND make_edit(HWND parent, int id, int x, int y, int w, int h, DWORD style)
{
    HWND e = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | ES_AUTOHSCROLL | style,
                             x, y, w, h, parent, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(e, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    return e;
}

/* 创建一个静态文字标签 */
static HWND make_label(HWND parent, const wchar_t *s, int x, int y, int w, int h)
{
    HWND l = CreateWindowExW(0, L"STATIC", s, WS_CHILD | WS_VISIBLE | SS_LEFT,
                             x, y, w, h, parent, NULL, NULL, NULL);
    SendMessageW(l, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    return l;
}

/* 创建一个下拉框 */
static HWND make_combo(HWND parent, int id, int x, int y, int w)
{
    HWND c = CreateWindowExW(0, L"COMBOBOX", L"",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
                             x, y, w, 220, parent, (HMENU)(INT_PTR)id, NULL, NULL);
    SendMessageW(c, WM_SETFONT, (WPARAM)g_fUI, TRUE);
    return c;
}

/* 把已有标签填进下拉框 */
static void fill_tag_combo(void)
{
    wchar_t tags[64][TAG_LEN];
    int n = collect_tags(tags, 64);
    const wchar_t *base[4] = { L"工作", L"学习", L"生活", L"其他" };
    int i, j;

    for (i = 0; i < 4; i++) SendMessageW(g_cbTag, CB_ADDSTRING, 0, (LPARAM)base[i]);
    for (i = 0; i < n; i++) {
        int dup = 0;
        for (j = 0; j < 4; j++) if (!wcscmp(tags[i], base[j])) { dup = 1; break; }
        if (!dup) SendMessageW(g_cbTag, CB_ADDSTRING, 0, (LPARAM)tags[i]);
    }
}

/* 弹出新增 / 修改对话框，返回用户是否点了确定 */
static int show_task_dialog(HWND parent, Task *src, int isNew)
{
    static int reg = 0;
    WNDCLASSEXW wc;
    HWND dlg, ok, cancel;
    MSG msg;
    RECT pr, dr;
    wchar_t dbuf[64], pbuf[256], tagList[64][TAG_LEN];
    int px, py, i, nTags, selIdx = 0;

    g_dlgOK = 0;
    if (isNew) {
        time_t now = time(NULL) + 7 * 86400;
        struct tm *lt = localtime(&now);
        /* 先接住调用方给的预填值（新增子任务时继承父任务的标签/优先级/截止日期），缺项再补默认 */
        g_dlgTask = *src;
        g_dlgTask.id = 0;
        g_dlgTask.isFinish = 0;
        g_dlgTask.folded = 0;
        g_dlgTask.create = 0;
        if (g_dlgTask.priority < 1 || g_dlgTask.priority > 5) g_dlgTask.priority = 3;
        if (g_dlgTask.year <= 0) {
            g_dlgTask.year = lt->tm_year + 1900;
            g_dlgTask.mon = lt->tm_mon + 1;
            g_dlgTask.day = lt->tm_mday;
        }
        g_dlgTask.parentId = g_dlgParent;
    } else {
        g_dlgTask = *src;
    }

    if (!reg) {
        memset(&wc, 0, sizeof wc);
        wc.cbSize = sizeof wc;
        wc.lpfnWndProc = DlgProc;
        wc.hInstance = (HINSTANCE)GetWindowLongPtrW(parent, GWLP_HINSTANCE);
        wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
        wc.hbrBackground = CreateSolidBrush(C_BG);
        wc.lpszClassName = L"TodoDlgV2";
        RegisterClassExW(&wc);
        reg = 1;
    }

    GetWindowRect(parent, &pr);
    dr.left = 0; dr.top = 0; dr.right = 470; dr.bottom = 392;
    AdjustWindowRectEx(&dr, WS_POPUP | WS_CAPTION | WS_SYSMENU, FALSE, 0);
    px = pr.left + ((pr.right - pr.left) - (dr.right - dr.left)) / 2;
    py = pr.top + ((pr.bottom - pr.top) - (dr.bottom - dr.top)) / 2;

    dlg = CreateWindowExW(WS_EX_DLGMODALFRAME, L"TodoDlgV2",
                          isNew ? (g_dlgParent ? L"新增子任务" : L"新增任务") : L"编辑任务",
                          WS_POPUP | WS_CAPTION | WS_SYSMENU,
                          px, py, dr.right - dr.left, dr.bottom - dr.top,
                          parent, NULL, NULL, NULL);
    if (!dlg) return 0;

    make_label(dlg, L"标题", 24, 24, 70, 24);
    g_edTitle = make_edit(dlg, ID_ED_TITLE, 100, 20, 330, 28, 0);

    make_label(dlg, L"标签", 24, 62, 70, 24);
    g_cbTag = make_combo(dlg, ID_CB_TAG, 100, 58, 150);
    fill_tag_combo();
    nTags = (int)SendMessageW(g_cbTag, CB_GETCOUNT, 0, 0);
    for (i = 0; i < nTags; i++) {
        wchar_t tmp[TAG_LEN];
        SendMessageW(g_cbTag, CB_GETLBTEXT, i, (LPARAM)tmp);
        if (!wcscmp(tmp, g_dlgTask.tag)) { selIdx = i; break; }
    }
    SendMessageW(g_cbTag, CB_SETCURSEL, selIdx, 0);

    make_label(dlg, L"优先级", 270, 62, 60, 24);
    g_cbPrio = make_combo(dlg, ID_CB_PRIO, 340, 58, 92);
    SendMessageW(g_cbPrio, CB_ADDSTRING, 0, (LPARAM)L"5 紧急");
    SendMessageW(g_cbPrio, CB_ADDSTRING, 0, (LPARAM)L"4 高");
    SendMessageW(g_cbPrio, CB_ADDSTRING, 0, (LPARAM)L"3 中");
    SendMessageW(g_cbPrio, CB_ADDSTRING, 0, (LPARAM)L"2 低");
    SendMessageW(g_cbPrio, CB_ADDSTRING, 0, (LPARAM)L"1 很低");
    SendMessageW(g_cbPrio, CB_SETCURSEL, 5 - g_dlgTask.priority, 0);

    make_label(dlg, L"截止日期", 24, 100, 70, 24);
    g_edDate = make_edit(dlg, ID_ED_DATE, 100, 96, 150, 28, 0);
    swprintf(dbuf, 64, L"%04d-%02d-%02d", g_dlgTask.year, g_dlgTask.mon, g_dlgTask.day);
    SetWindowTextW(g_edDate, dbuf);
    make_label(dlg, L"格式 2026-12-20", 262, 102, 150, 22);

    make_label(dlg, L"重复", 24, 138, 70, 24);
    g_cbRepeat = make_combo(dlg, ID_CB_REPEAT, 100, 134, 150);
    SendMessageW(g_cbRepeat, CB_ADDSTRING, 0, (LPARAM)L"不重复");
    SendMessageW(g_cbRepeat, CB_ADDSTRING, 0, (LPARAM)L"每天");
    SendMessageW(g_cbRepeat, CB_ADDSTRING, 0, (LPARAM)L"每周");
    SendMessageW(g_cbRepeat, CB_SETCURSEL, g_dlgTask.repeat, 0);

    /* 父任务信息 */
    if (g_dlgTask.parentId) {
        Task *pt = list_find(g_dlgTask.parentId);
        swprintf(pbuf, 256, L"父任务：#%d  %s", g_dlgTask.parentId, pt ? pt->title : L"(已删除)");
    } else {
        swprintf(pbuf, 256, L"父任务：无（顶层任务）");
    }
    make_label(dlg, pbuf, 262, 138, 180, 44);
    (void)tagList;

    make_label(dlg, L"备注", 24, 180, 70, 24);
    g_edRemark = make_edit(dlg, ID_ED_REMARK, 100, 176, 330, 92,
                           ES_MULTILINE | ES_AUTOVSCROLL | WS_VSCROLL);
    SetWindowTextW(g_edRemark, g_dlgTask.remark);

    ok = CreateWindowExW(0, L"BUTTON", L"确定",
                         WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_DEFPUSHBUTTON,
                         240, 292, 92, 34, dlg, (HMENU)IDOK, NULL, NULL);
    SendMessageW(ok, WM_SETFONT, (WPARAM)g_fUI, TRUE);

    cancel = CreateWindowExW(0, L"BUTTON", L"取消",
                             WS_CHILD | WS_VISIBLE | WS_TABSTOP,
                             342, 292, 92, 34, dlg, (HMENU)IDCANCEL, NULL, NULL);
    SendMessageW(cancel, WM_SETFONT, (WPARAM)g_fUI, TRUE);

    g_dlg = dlg;
    EnableWindow(parent, FALSE);
    ShowWindow(dlg, SW_SHOW);
    UpdateWindow(dlg);
    SetFocus(g_edTitle);
    SendMessageW(g_edTitle, EM_SETSEL, 0, -1);

    while (g_dlg && GetMessageW(&msg, NULL, 0, 0)) {
        if (!g_dlg) break;
        if (!IsDialogMessageW(g_dlg, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }

    EnableWindow(parent, TRUE);
    SetActiveWindow(parent);
    return g_dlgOK;
}





/*==========================================================================
 *  八、操作
 *  ------------------------------------------------------------------------
 *  增删改、完成、筛选菜单、导出、备份、复制粘贴、按钮分发
 *==========================================================================*/
/* 把对话框里填的内容写回任务结构 */
static void apply_fields(Task *t)
{
    wcsncpy(t->title, g_dlgTask.title, TITLE_LEN - 1);
    t->title[TITLE_LEN - 1] = 0;
    wcsncpy(t->remark, g_dlgTask.remark, REMARK_LEN - 1);
    t->remark[REMARK_LEN - 1] = 0;
    wcsncpy(t->tag, g_dlgTask.tag, TAG_LEN - 1);
    t->tag[TAG_LEN - 1] = 0;
    t->priority = g_dlgTask.priority;
    t->repeat = g_dlgTask.repeat;
    t->year = g_dlgTask.year;
    t->mon = g_dlgTask.mon;
    t->day = g_dlgTask.day;
}

/* 子任务全部完成时，自动把父任务也标记为完成 */
static void check_parent_done(Task *child)
{
    Task *p;
    int any = 0, all = 1;
    if (!child->parentId) return;
    p = list_find(child->parentId);
    if (!p || p->isFinish) return;
    for (Task *q = g_list.head; q; q = q->next) {
        if (q->parentId == p->id) {
            any = 1;
            if (!q->isFinish) all = 0;
        }
    }
    if (any && all) {
        p->isFinish = 1;
        heap_remove(p);
        log_upsert(p);
    }
}

/* 新增任务；作为子任务时继承父任务的标签、优先级、截止日期 */
static void act_add(int asChild)
{
    Task proto, *t;
    int newId;

    memset(&proto, 0, sizeof proto);
    g_dlgParent = 0;
    if (asChild) {
        Task *s = cur_task();
        if (!s) {
            MessageBoxW(g_hwnd, L"请先选中一个父任务。", L"提示", MB_ICONINFORMATION | MB_OK);
            return;
        }
        /* 选中的是子任务时，挂到它所属的父任务下，保持父子两层结构 */
        g_dlgParent = s->parentId ? s->parentId : s->id;
        {
            Task *par = hash_get(g_dlgParent);
            if (par) {
                /* 继承父任务的标签 / 优先级 / 截止日期，减少重复输入 */
                proto.tag[0] = 0;
                wcsncpy(proto.tag, par->tag, TAG_LEN - 1);
                proto.priority = par->priority;
                proto.year = par->year;
                proto.mon = par->mon;
                proto.day = par->day;
                proto.repeat = 0;          /* 重复靠父任务驱动，子任务不重复 */
            }
        }
    }
    if (!show_task_dialog(g_hwnd, &proto, 1)) return;

    undo_push();
    t = (Task *)calloc(1, sizeof(Task));
    if (!t) return;
    t->id = g_list.nextId++;
    t->parentId = g_dlgParent;
    t->heapPos = -1;
    t->create = (int)time(NULL);
    apply_fields(t);
    list_append(t);
    hash_put(t);
    heap_add(t);
    newId = t->id;
    log_upsert(t);

    refresh_view();
    for (int i = 0; i < g_rowN; i++)
        if (g_rows[i].type == 0 && g_rows[i].t->id == newId) g_sel = i;
}

/* 修改当前任务（改完修正堆序并写日志） */
static void act_edit(void)
{
    Task *t = cur_task();
    if (!t) return;
    g_dlgParent = t->parentId;
    if (!show_task_dialog(g_hwnd, t, 0)) return;

    undo_push();
    apply_fields(t);
    heap_update(t);
    log_upsert(t);
    refresh_view();
}

/* 删除单条：哈希、堆、链表、日志一起处理 */
static void delete_one(Task *t)
{
    hash_del(t);
    heap_remove(t);
    list_unlink(t);
    log_delete(t->id);
    free(t);
}

/* 删除任务，支持多选，连带删除子任务，删除前确认 */
static void act_delete(void)
{
    int n = sel_count();
    Task *t = cur_task();
    wchar_t msg[256];

    if (n == 0 && !t) return;
    if (n > 1) swprintf(msg, 256, L"确定删除选中的 %d 个任务吗？子任务也会一起删除。", n);
    else       swprintf(msg, 256, L"确定要删除这个任务吗？\n子任务会一起删除，删除后可用 Ctrl+Z 撤销。");

    if (MessageBoxW(g_hwnd, msg, L"删除确认", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return;

    undo_push();

    if (n > 1) {
        for (Task *p = g_list.head, *nx; p; p = nx) {
            nx = p->next;
            if (!p->sel) continue;
            /* 连带删除其子任务 */
            for (Task *q = g_list.head, *qx; q; q = qx) {
                qx = q->next;
                if (q->parentId == p->id) delete_one(q);
            }
            delete_one(p);
        }
        sel_clear();
    } else if (t) {
        int id = t->id;
        for (Task *q = g_list.head, *qx; q; q = qx) {
            qx = q->next;
            if (q->parentId == id) delete_one(q);
        }
        if ((t = list_find(id)) != NULL) delete_one(t);
    }
    refresh_view();
}

/* 完成 / 取消完成单条；重复任务完成后自动生成下一次 */
static void finish_one(Task *t, int finish)
{
    if (!t || t->isFinish == finish) return;
    t->isFinish = finish;
    if (finish) {
        heap_remove(t);
        log_upsert(t);
        check_parent_done(t);

        /* 重复任务：完成后自动生成下一次 */
        if (t->repeat) {
            Task *n = (Task *)calloc(1, sizeof(Task));
            if (n) {
                *n = *t;
                n->id = g_list.nextId++;
                n->isFinish = 0;
                n->heapPos = -1;
                n->prev = n->next = NULL;
                n->sel = 0;
                n->create = (int)time(NULL);
                date_add(&n->year, &n->mon, &n->day, t->repeat == 1 ? 1 : 7);
                list_append(n);
                hash_put(n);
                heap_add(n);
                log_upsert(n);
            }
        }
    } else {
        heap_add(t);
        log_upsert(t);
    }
}

/* 批量完成或批量撤销完成 */
static void act_finish(int finish)
{
    int n = sel_count();
    Task *t = cur_task();

    if (n == 0 && !t) return;
    undo_push();

    if (n > 1) {
        for (Task *p = g_list.head; p; p = p->next)
            if (p->sel) finish_one(p, finish);
    } else if (t) {
        finish_one(t, finish);
    }
    refresh_view();
}

/* 空格键：切换当前任务的完成状态 */
static void act_toggle_current(void)
{
    Task *t = cur_task();
    if (!t) return;
    undo_push();
    finish_one(t, t->isFinish ? 0 : 1);
    refresh_view();
}

/* 弹出菜单并返回用户选中的命令编号 */
static int run_popup(HMENU m)
{
    POINT pt;
    int cmd;
    GetCursorPos(&pt);
    SetForegroundWindow(g_hwnd);
    cmd = (int)TrackPopupMenu(m, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN | TPM_RIGHTBUTTON,
                              pt.x, pt.y, 0, g_hwnd, NULL);
    DestroyMenu(m);
    PostMessageW(g_hwnd, WM_NULL, 0, 0);
    return cmd;
}

/* 状态列筛选菜单 */
static void show_status_menu(void)
{
    HMENU m = CreatePopupMenu();
    int cmd;
    if (!m) return;
    AppendMenuW(m, MF_STRING | (g_filter == 0 ? MF_CHECKED : MF_UNCHECKED), 2400, L"全部状态");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING | (g_filter == 1 ? MF_CHECKED : MF_UNCHECKED), 2401, L"未完成");
    AppendMenuW(m, MF_STRING | (g_filter == 2 ? MF_CHECKED : MF_UNCHECKED), 2402, L"已完成");
    AppendMenuW(m, MF_STRING | (g_filter == 3 ? MF_CHECKED : MF_UNCHECKED), 2403, L"已过期");

    cmd = run_popup(m);
    if (cmd == 2400) g_filter = 0;
    else if (cmd == 2401) g_filter = 1;
    else if (cmd == 2402) g_filter = 2;
    else if (cmd == 2403) g_filter = 3;
    else return;
    refresh_view();
}

/* 优先级列筛选菜单 */
static void show_prio_menu(void)
{
    HMENU m = CreatePopupMenu();
    wchar_t buf[64];
    int cmd, p;
    if (!m) return;
    AppendMenuW(m, MF_STRING | (g_prioFilter == 0 ? MF_CHECKED : MF_UNCHECKED), 2500, L"全部优先级");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (p = 5; p >= 1; p--) {
        swprintf(buf, 64, L"%d 级 · %ls", p, prio_text(p));
        AppendMenuW(m, MF_STRING | (g_prioFilter == p ? MF_CHECKED : MF_UNCHECKED), 2500 + p, buf);
    }

    cmd = run_popup(m);
    if (cmd >= 2500 && cmd <= 2505) g_prioFilter = cmd - 2500;
    else return;
    refresh_view();
}

/* 截止日期两级菜单：先选年份，再选月份 */
static void show_date_menu(void)
{
    HMENU m = CreatePopupMenu();
    HMENU sub;
    wchar_t buf[64];
    int cmd, i, yN = 0;
    int g_yYear[64];
    if (!m) return;

    collect_months();
    /* 从年月表里抽出不重复的年份（已升序） */
    for (i = 0; i < g_mN; i++)
        if (yN == 0 || g_yYear[yN - 1] != g_mYear[i]) g_yYear[yN++] = g_mYear[i];

    AppendMenuW(m, MF_STRING | (!g_monthY ? MF_CHECKED : MF_UNCHECKED), 2600, L"全部日期");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);

    for (i = 0; i < yN; i++) {
        int y = g_yYear[i], mo;
        sub = CreatePopupMenu();
        swprintf(buf, 64, L"%d 年（全年）", y);
        AppendMenuW(sub, MF_STRING | ((g_monthY == y && !g_monthM) ? MF_CHECKED : MF_UNCHECKED),
                    3000 + i * 16, buf);
        AppendMenuW(sub, MF_SEPARATOR, 0, NULL);
        for (mo = 1; mo <= 12; mo++) {
            int k, has = 0;
            for (k = 0; k < g_mN; k++)
                if (g_mYear[k] == y && g_mMon[k] == mo) { has = 1; break; }
            if (!has) continue;
            swprintf(buf, 64, L"%d 月", mo);
            AppendMenuW(sub, MF_STRING | ((g_monthY == y && g_monthM == mo) ? MF_CHECKED : MF_UNCHECKED),
                        3000 + i * 16 + mo, buf);
        }
        swprintf(buf, 64, L"%d 年", y);
        AppendMenuW(m, MF_POPUP, (UINT_PTR)sub, buf);
    }
    if (yN == 0) AppendMenuW(m, MF_STRING | MF_GRAYED, 2699, L"（暂无日期）");

    cmd = run_popup(m);
    if (cmd == 2600) {
        g_monthY = 0; g_monthM = 0;
    } else if (cmd >= 3000) {
        int idx = (cmd - 3000) / 16;
        if (idx >= yN) return;
        g_monthY = g_yYear[idx];
        g_monthM = (cmd - 3000) % 16;   /* 0 表示整年 */
    } else {
        return;
    }
    refresh_view();
}

/* 标签列筛选菜单 */
static void show_tag_menu(void)
{
    HMENU m = CreatePopupMenu();
    wchar_t tags[64][TAG_LEN];
    int n, i, cmd;
    if (!m) return;
    n = collect_tags(tags, 64);
    AppendMenuW(m, MF_STRING | (g_tagFilter < 0 ? MF_CHECKED : MF_UNCHECKED), 2700, L"全部标签");
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    for (i = 0; i < n; i++) {
        UINT fl = MF_STRING | (g_tagFilter == i ? MF_CHECKED : MF_UNCHECKED);
        AppendMenuW(m, fl, 2701 + i, tags[i]);
    }
    if (n == 0) AppendMenuW(m, MF_STRING | MF_GRAYED, 2799, L"（暂无标签）");

    cmd = run_popup(m);
    if (cmd == 2700) g_tagFilter = -1;
    else if (cmd >= 2701 && cmd < 2701 + n) g_tagFilter = cmd - 2701;
    else return;
    refresh_view();
}

/* 排序菜单：ID 排序、六种排序、清除全部筛选 */
static void show_sort_menu(void)
{
    HMENU m = CreatePopupMenu();
    int i, cmd;
    if (!m) return;
    /* ID 排序放在第一项，与其他排序并排，不单独成组 */
    AppendMenuW(m, MF_STRING | (g_idSort ? MF_CHECKED : MF_UNCHECKED), 2106, L"ID 排序（正序）");
    for (i = 0; i < 6; i++) {
        UINT fl = MF_STRING | (g_sortMode == i && !g_idSort ? MF_CHECKED : MF_UNCHECKED);
        AppendMenuW(m, fl, 2100 + i, sort_mode_name(i));
    }
    AppendMenuW(m, MF_SEPARATOR, 0, NULL);
    AppendMenuW(m, MF_STRING, 2300, L"清除全部筛选");

    cmd = run_popup(m);
    if (cmd >= 2100 && cmd < 2106) {
        g_sortMode = cmd - 2100;
        g_idSort = 0;                 /* 选了别的排序，就退出 ID 箭头排序 */
    } else if (cmd == 2106) {
        g_idSort = 1;                 /* 从菜单进入 ID 排序，默认正序；倒序点表头箭头 */
    } else if (cmd == 2300) {
        g_filter = 0;
        g_prioFilter = 0;
        g_monthY = 0; g_monthM = 0;
        g_tagFilter = -1;
        g_sortMode = 0;
        g_idSort = 1;                 /* 清除全部筛选后回到默认的 ID 正序视图 */
    } else {
        return;
    }
    refresh_view();
}

/* 导出 CSV（带 BOM，Excel 直接打开不乱码） */
static void act_export_csv(void)
{
    FILE *fp = _wfopen(CSV_FILE, L"w");
    if (!fp) {
        MessageBoxW(g_hwnd, L"导出失败：无法创建文件。", L"错误", MB_ICONERROR | MB_OK);
        return;
    }
    fprintf(fp, "\xEF\xBB\xBF");   /* UTF-8 BOM，Excel 打开不乱码 */
    fprintf(fp, "ID,父任务,标题,标签,优先级,截止日期,重复,状态,创建时间,备注\n");
    for (Task *p = g_list.head; p; p = p->next) {
        char title[TITLE_LEN * 4], tag[TAG_LEN * 4], rem[REMARK_LEN * 4];
        w_to_u8(p->title, title, sizeof title);
        w_to_u8(p->tag, tag, sizeof tag);
        w_to_u8(p->remark, rem, sizeof rem);
        fprintf(fp, "%d,%d,\"%s\",\"%s\",%d,%04d-%02d-%02d,%s,%s,%d,\"%s\"\n",
                p->id, p->parentId, title, tag, p->priority,
                p->year, p->mon, p->day,
                p->repeat ? "重复" : "一次",
                p->isFinish ? "已完成" : "未完成",
                p->create, rem);
    }
    fclose(fp);
    MessageBoxW(g_hwnd, L"已导出到 todo_export.csv（可用 Excel 打开）", L"导出成功",
                MB_ICONINFORMATION | MB_OK);
}

/* 从备份文件恢复数据 */
static void act_restore_backup(void)
{
    if (GetFileAttributesW(BAK_FILE) == INVALID_FILE_ATTRIBUTES) {
        MessageBoxW(g_hwnd, L"还没有备份文件。\n每次启动程序都会把上一次的数据自动备份。",
                    L"提示", MB_ICONINFORMATION | MB_OK);
        return;
    }
    if (MessageBoxW(g_hwnd, L"确定用备份覆盖当前数据吗？\n当前修改会丢失（可用 Ctrl+Z 撤销）。",
                    L"恢复备份", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) != IDYES)
        return;

    undo_push();
    CopyFileW(BAK_FILE, SNAP_FILE, FALSE);
    DeleteFileW(LOG_FILE);
    storage_load();
    refresh_view();
    MessageBoxW(g_hwnd, L"已从备份恢复。", L"完成", MB_ICONINFORMATION | MB_OK);
}

/* 复制选中任务到剪贴板（内部文本格式） */
static void act_copy(void)
{
    Task *t = cur_task();
    wchar_t buf[512];
    int n = sel_count();
    if (!t && n == 0) return;
    if (n > 1)
        swprintf(buf, 512, L"%d 个待办任务", n);
    else
        swprintf(buf, 512, L"%s（优先级 %d，截止 %04d-%02d-%02d）",
                 t->title, t->priority, t->year, t->mon, t->day);

    if (OpenClipboard(g_hwnd)) {
        HGLOBAL h;
        EmptyClipboard();
        h = GlobalAlloc(GMEM_MOVEABLE, (wcslen(buf) + 1) * sizeof(wchar_t));
        if (h) {
            wchar_t *p = (wchar_t *)GlobalLock(h);
            wcscpy(p, buf);
            GlobalUnlock(h);
            SetClipboardData(CF_UNICODETEXT, h);
        }
        CloseClipboard();
    }
}

/* 从剪贴板粘贴任务 */
static void act_paste(void)
{
    Task *t;
    wchar_t buf[512];
    int newId;

    if (!OpenClipboard(g_hwnd)) return;
    {
        HANDLE h = GetClipboardData(CF_UNICODETEXT);
        if (!h) { CloseClipboard(); return; }
        {
            wchar_t *p = (wchar_t *)GlobalLock(h);
            if (p) { wcsncpy(buf, p, 511); buf[511] = 0; GlobalUnlock(h); }
            else buf[0] = 0;
        }
        CloseClipboard();
    }
    if (!buf[0]) return;
    for (wchar_t *p = buf; *p; p++) if (*p == L'\r' || *p == L'\n') { *p = 0; break; }

    undo_push();
    t = (Task *)calloc(1, sizeof(Task));
    if (!t) return;
    t->id = g_list.nextId++;
    t->priority = 3;
    t->heapPos = -1;
    t->create = (int)time(NULL);
    wcsncpy(t->title, buf, TITLE_LEN - 1);
    sanitize_w(t->title);
    date_add(&t->year, &t->mon, &t->day, 0);
    today(&t->year, &t->mon, &t->day);
    date_add(&t->year, &t->mon, &t->day, 7);
    list_append(t);
    hash_put(t);
    heap_add(t);
    newId = t->id;
    log_upsert(t);

    refresh_view();
    for (int i = 0; i < g_rowN; i++)
        if (g_rows[i].type == 0 && g_rows[i].t->id == newId) g_sel = i;
}

/* 工具条按钮的分发 */
static void do_button(int id)
{
    switch (id) {
    case 1: act_add(0); refresh_view(); break;
    case 2: act_add(1); refresh_view(); break;
    case 3: act_edit(); break;
    case 4: act_delete(); break;
    case 5: act_finish(1); break;
    case 6: act_finish(0); break;
    case 9: act_export_csv(); break;
    case 10: act_restore_backup(); break;
    case 11: show_status_menu(); break;
    case 12: show_status_menu(); break;
    case 13: show_status_menu(); break;
    case 14: show_status_menu(); break;
    case 15: show_sort_menu(); break;
    case 17: do_undo(); refresh_view(); break;
    case 18: do_redo(); refresh_view(); break;
    }
}





/*==========================================================================
 *  九、窗口过程
 *  ------------------------------------------------------------------------
 *  WndProc 消息分流：绘制、鼠标、键盘、输入法、定时器
 *==========================================================================*/
/* 滚动若干行，并夹在合法范围内 */
static void scroll_by(int delta)
{
    g_scroll += delta;
    if (g_scroll > g_rowN - 1) g_scroll = g_rowN - 1;
    if (g_scroll < 0) g_scroll = 0;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 关键词变化后重算视图 */
static void search_apply(void)
{
    refresh_view();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 往关键词末尾追加字符 */
static void search_append(const wchar_t *s)
{
    int n = (int)wcslen(g_search), k = (int)wcslen(s);
    if (n + k > 40) k = 40 - n;
    if (k <= 0) return;
    wcsncat(g_search, s, k);
    search_apply();
}

/* 退格：删掉关键词最后一个字符 */
static void search_back(void)
{
    int n = (int)wcslen(g_search);
    if (n > 0) { g_search[n - 1] = 0; search_apply(); }
}

/* 搜索框失焦 */
static void search_blur(void)
{
    g_focusSearch = 0;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 刷新：重算今天日期、过期状态、剩余天数 */
static void do_refresh(void)
{
    SYSTEMTIME st;
    GetLocalTime(&st);
    g_todayY = st.wYear;
    g_todayM = st.wMonth;
    g_todayD = st.wDay;
    swprintf(g_refreshMsg, 32, L"已刷新 %02d:%02d", st.wHour, st.wMinute);
    g_loadErr = 0;
    refresh_view();
}

/* 主窗口消息处理：绘制、鼠标、键盘、定时器全在这里分流 */
static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    /* 建窗：加载数据、建两个定时器、提示坏行 */
    case WM_CREATE:
        g_hwnd = hwnd;
        list_init();
        storage_load();
        build_rows();
        SetTimer(hwnd, ID_TIMER_D, 30000, NULL);   /* 每 30 秒看一眼有没有跨天 */
        SetTimer(hwnd, ID_TIMER_C, 530, NULL);     /* 搜索光标闪烁 */
        {
            SYSTEMTIME st;
            GetLocalTime(&st);
            g_todayY = st.wYear; g_todayM = st.wMonth; g_todayD = st.wDay;
            swprintf(g_refreshMsg, 32, L"已刷新 %02d:%02d", st.wHour, st.wMinute);
        }
        if (g_loadErr > 0) {
            wchar_t buf[256];
            swprintf(buf, 256, L"读取数据时跳过 %d 行损坏记录。", g_loadErr);
            MessageBoxW(hwnd, buf, L"数据提示", MB_ICONWARNING | MB_OK);
        }
        return 0;

    /* 三个定时器：动画帧、光标闪烁、每 30 秒的跨天检查 */
    case WM_TIMER: {
        SYSTEMTIME st;
        if (wp == ID_TIMER_A) {          /* 过渡动画：一帧 16ms，走完就收工 */
            if (g_animStep < ANIM_STEPS) g_animStep++;
            if (g_animStep >= ANIM_STEPS) {
                KillTimer(hwnd, ID_TIMER_A);
                anim_free();
            }
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == ID_TIMER_C) {          /* 光标闪烁 */
            if (g_focusSearch) {
                g_caretOn = !g_caretOn;
                InvalidateRect(hwnd, NULL, FALSE);
            } else if (!g_caretOn) {
                g_caretOn = 1;
            }
            return 0;
        }
        if (wp != ID_TIMER_D) break;
        GetLocalTime(&st);
        if (st.wYear != g_todayY || st.wMonth != g_todayM || st.wDay != g_todayD) {
            do_refresh();   /* 跨天：今天到期 / 已过期 / 剩余天数全部重算 */
        }
        return 0;
    }

    /* 中文输入法：把候选窗定位到搜索框，取回上屏结果 */
    /* 输入法：把候选窗挪到搜索框下面 */
    case WM_IME_STARTCOMPOSITION: {
        HIMC imc = ImmGetContext(hwnd);
        if (imc) {
            COMPOSITIONFORM cf;
            cf.dwStyle = CFS_POINT;
            cf.ptCurrentPos.x = SB_X + 34;
            cf.ptCurrentPos.y = SB_Y + SB_H;
            ImmSetCompositionWindow(imc, &cf);
            ImmReleaseContext(hwnd, imc);
        }
        return 0;
    }
    /* 输入法上屏：取回汉字填进搜索框 */
    case WM_IME_COMPOSITION:
        if (lp & GCS_RESULTSTR) {
            HIMC imc = ImmGetContext(hwnd);
            if (imc) {
                LONG n = ImmGetCompositionStringW(imc, GCS_RESULTSTR, NULL, 0);
                if (n > 0) {
                    wchar_t *buf = (wchar_t *)malloc(n + sizeof(wchar_t));
                    if (buf) {
                        ImmGetCompositionStringW(imc, GCS_RESULTSTR, buf, n);
                        buf[n / sizeof(wchar_t)] = 0;
                        search_append(buf);
                        free(buf);
                    }
                }
                ImmReleaseContext(hwnd, imc);
            }
        }
        return 0;

    /* 子控件命令（本程序以自绘为主，这里只做兜底） */
    case WM_COMMAND: {
        int id = LOWORD(wp);
        (void)id;
        break;
    }

    /* 背景由我们整块绘制，告诉系统不用擦，避免闪烁 */
    case WM_ERASEBKGND:
        return 1;

    /* 绘制入口：双缓冲画整屏 */
    case WM_PAINT:
        paint(hwnd);
        return 0;

    /* 供 PrintWindow 截图用 */
    case WM_PRINTCLIENT: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        draw_scene((HDC)wp, rc.right, rc.bottom);
        return 0;
    }

    /* 尺寸变化：重算布局再重绘（自适应关键） */
    case WM_SIZE: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        layout_ui(rc.right, rc.bottom);   /* 最大化 / 拉伸时重新排版，再重绘 */
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    /* 悬停：算出光标下的按钮、行、表头列，变化才重绘 */
    case WM_MOUSEMOVE: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int hb = hit_button(x, y);
        int hr = row_at(x, y);
        int hh = hit_filter_col(x, y);
        if (x >= g_themeRc.left && x < g_themeRc.right &&
            y >= g_themeRc.top && y < g_themeRc.bottom) {
            hb = -2;          /* 主题切换按钮的高亮，用 -2 与普通按钮区分 */
            hr = -1; hh = 0;
        }
        if (hb >= 0) { hr = -1; hh = 0; }
        if (hb != g_hover || hr != g_hoverRow || hh != g_hoverCol) {
            g_hover = hb;
            g_hoverRow = hr;
            g_hoverCol = hh;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof tme;
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd;
            TrackMouseEvent(&tme);
        }
        return 0;
    }

    /* 鼠标离开窗口：清掉所有悬停态 */
    case WM_MOUSELEAVE:
        if (g_hover != -1 || g_hoverRow != -1 || g_hoverCol) {
            g_hover = -1;
            g_hoverRow = -1;
            g_hoverCol = 0;
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    /* 左键按下：按“主题按钮→搜索框→工具条→表头→胶囊→行”的顺序做命中测试 */
    case WM_LBUTTONDOWN: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int b = hit_button(x, y);

        /* 右上角：浅色 / 深色主题切换（切换时做一次淡入淡出） */
        if (x >= g_themeRc.left && x < g_themeRc.right &&
            y >= g_themeRc.top && y < g_themeRc.bottom) {
            anim_capture();
            apply_theme(!g_dark);
            theme_save();
            anim_start();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        /* 标题栏搜索框：点框内聚焦输入，点右侧 ✕ 清空关键词 */
        if (x >= SB_X && x < SB_X + SB_W && y >= SB_Y && y < SB_Y + SB_H) {
            if (g_search[0] && x >= SB_X + SB_W - 32) {
                g_search[0] = 0;
                search_apply();
            }
            g_focusSearch = 1;
            g_caretOn = 1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (g_focusSearch) search_blur();   /* 点别处收回焦点，快捷键照常可用 */

        if (b > 0) {
            if (!btn_enabled(b)) return 0;
            g_pressed = b;
            SetCapture(hwnd);
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        {
            /* ID 列表头整格可点：在正序 / 倒序之间切换 */
            if (hit_id_sort(x, y)) {
                g_idSort = (g_idSort == 1) ? 2 : 1;
                refresh_view();
                return 0;
            }
        }
        {
            /* 点表头：状态 / 优先级 / 截止日期 / 标签，各弹自己的分选 */
            int col = hit_filter_col(x, y);
            if (col == 1) { show_status_menu(); return 0; }
            if (col == 2) { show_prio_menu(); return 0; }
            if (col == 3) { show_date_menu(); return 0; }
            if (col == 4) { show_tag_menu(); return 0; }
        }
        {
            /* 点小标签末尾的 ✕：只关掉这一项筛选 */
            int i;
            for (i = 0; i < g_chipXN; i++) {
                RECT c = g_chipX[i];
                if (x >= c.left && x < c.right && y >= c.top && y < c.bottom) {
                    switch (g_chipFid[i]) {
                    case 1: g_filter = 0; break;
                    case 2: g_prioFilter = 0; break;
                    case 3: g_monthY = 0; g_monthM = 0; break;
                    case 4: g_tagFilter = -1; break;
                    }
                    refresh_view();
                    return 0;
                }
            }
        }
        if (g_clearRc.right > g_clearRc.left &&
            x >= g_clearRc.left && x < g_clearRc.right &&
            y >= g_clearRc.top && y < g_clearRc.bottom) {
            g_filter = 0;
            g_prioFilter = 0;
            g_monthY = 0; g_monthM = 0;
            g_tagFilter = -1;
            refresh_view();
            return 0;
        }
        /* 详情面板里点「父任务」那一行：跳到父任务 */
        if (g_parentRc.right > g_parentRc.left &&
            x >= g_parentRc.left && x < g_parentRc.right &&
            y >= g_parentRc.top && y < g_parentRc.bottom) {
            Task *s = cur_task();
            if (s && s->parentId) {
                for (int i = 0; i < g_rowN; i++) {
                    if (g_rows[i].type == 0 && g_rows[i].t->id == s->parentId) {
                        sel_clear();
                        g_sel = i;
                        /* 让父任务滚进可视区 */
                        if (g_sel < g_scroll) g_scroll = g_sel;
                        else if (g_sel >= g_scroll + (g_visibleRows ? g_visibleRows : 10))
                            g_scroll = g_sel - (g_visibleRows ? g_visibleRows : 10) + 1;
                        if (g_scroll < 0) g_scroll = 0;
                        InvalidateRect(hwnd, NULL, FALSE);
                        return 0;
                    }
                }
            }
            return 0;
        }
        {
            int fr;
            if (hit_fold(x, y, &fr)) {          /* 点折叠三角：收起 / 展开子任务 */
                Task *p = g_rows[fr].t;
                anim_capture();                 /* 先抓住收起前的画面，用于过渡 */
                p->folded = !p->folded;
                g_sel = fr;
                log_upsert(p);
                refresh_view();
                anim_start();
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
        }
        {
            int r = row_at(x, y);
            if (r >= 0) {
                if (g_rows[r].type == 1) return 0;
                if (GetKeyState(VK_CONTROL) < 0) {
                    sel_toggle(g_rows[r].t);
                } else {
                    sel_clear();
                }
                g_sel = r;
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;
    }

    /* 左键抬起：按下与抬起在同一按钮才算点击 */
    case WM_LBUTTONUP: {
        int x = GET_X_LPARAM(lp), y = GET_Y_LPARAM(lp);
        int b = g_pressed;
        if (b > 0) {
            int hit = hit_button(x, y);
            g_pressed = -1;
            ReleaseCapture();
            InvalidateRect(hwnd, NULL, FALSE);
            if (hit == b) do_button(b);
        }
        return 0;
    }

    /* 双击已禁用（防误触），改任务请用 Enter / Ctrl+D */
    case WM_LBUTTONDBLCLK:
        /* 双击不再编辑（避免误触），编辑请用 Enter 或 Ctrl+D、工具栏「修改」 */
        return 0;

    /* 滚轮：一次滚 3 行 */
    case WM_MOUSEWHEEL:
        scroll_by(-GET_WHEEL_DELTA_WPARAM(wp) / 120 * 3);
        return 0;

    /* 按键：方向键、回车、删除、F3/F5/F12 等 */
    case WM_KEYDOWN:
        if (g_focusSearch && wp != VK_F3 && wp != VK_F5 && wp != VK_F12 && wp != VK_ESCAPE) {
            if (wp == VK_DOWN || wp == VK_UP) search_blur();   /* 方向键回到列表 */
            else return 0;
        }
        switch (wp) {
        case VK_DOWN:
            if (g_sel < g_rowN - 1) {
                g_sel++;
                if (g_sel >= g_scroll + (g_visibleRows ? g_visibleRows : 10)) scroll_by(1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case VK_UP:
            if (g_sel > 0) {
                g_sel--;
                if (g_sel < g_scroll) scroll_by(-1);
                InvalidateRect(hwnd, NULL, FALSE);
            }
            return 0;
        case VK_RETURN:
            act_edit();
            return 0;
        case VK_DELETE:
            act_delete();
            return 0;
        case VK_INSERT:
            act_add(0);
            refresh_view();
            return 0;
        case VK_SPACE:
            act_toggle_current();
            return 0;
        case VK_F3:
            g_focusSearch = 1;
            g_caretOn = 1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        case VK_F5:
            do_refresh();
            MessageBeep(MB_OK);
            return 0;
        case VK_F12: {
            wchar_t path[MAX_PATH];
            GetModuleFileNameW(NULL, path, MAX_PATH);
            {
                wchar_t *p = wcsrchr(path, L'\\');
                if (p) p[1] = 0;
            }
            wcscat(path, L"screenshot.bmp");
            save_scene_bmp(path);
            MessageBeep(MB_OK);
            return 0;
        }
        }
        return 0;

    /* 字符输入：搜索框聚焦时走搜索，否则处理 Ctrl 组合键 */
    case WM_CHAR:
        if (g_focusSearch) {          /* 搜索框聚焦：字符进搜索词，屏蔽全局快捷键 */
            if (wp == VK_BACK) { search_back(); return 0; }
            if (wp == VK_ESCAPE) { g_search[0] = 0; search_apply(); search_blur(); return 0; }
            if (wp == L'\r' || wp == L'\n' || wp == VK_TAB) {
                search_blur();
                for (int i = 0; i < g_rowN; i++)
                    if (g_rows[i].type == 0) { g_sel = i; g_scroll = 0; break; }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
            if (wp >= 32 && wp != 127) {
                wchar_t s[2] = { (wchar_t)wp, 0 };
                search_append(s);
            }
            return 0;
        }
        if (wp == 1) {   /* Ctrl+A */
            for (Task *p = g_list.head; p; p = p->next) p->sel = 1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == 26) { do_undo(); refresh_view(); return 0; }   /* Ctrl+Z */
        if (wp == 25) { do_redo(); refresh_view(); return 0; }   /* Ctrl+Y */
        if (wp == 3)  { act_copy(); return 0; }                  /* Ctrl+C */
        if (wp == 22) { act_paste(); return 0; }                 /* Ctrl+V */
        if (wp == 14) { act_add(0); refresh_view(); return 0; }  /* Ctrl+N */
        if (wp == 20) {                                          /* Ctrl+T 换肤 */
            anim_capture();
            apply_theme(!g_dark);
            theme_save();
            anim_start();
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }
        if (wp == 4)  { act_edit(); return 0; }                  /* Ctrl+D */
        return 0;

    /* 限制最小窗口尺寸，防止布局被压坏 */
    case WM_GETMINMAXINFO: {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        mm->ptMinTrackSize.x = WIN_W + 16;
        mm->ptMinTrackSize.y = WIN_H + 40;
        return 0;
    }

    case WM_CLOSE:
        DestroyWindow(hwnd);
        return 0;

    case WM_DESTROY:
        storage_save_full();
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}





/*==========================================================================
 *  十、入口
 *  ------------------------------------------------------------------------
 *  WinMain：读主题、建字体、注册窗口类、跑消息循环
 *==========================================================================*/
/* 程序入口：读主题、建字体、建窗口、跑消息循环 */
int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR lpCmd, int nShow)
{
    WNDCLASSEXW wc;
    HWND hwnd;
    RECT rc;
    MSG msg;

    (void)hPrev;
    (void)lpCmd;

    theme_load();   /* 读上一次选的主题（没有就浅色） */

    g_fHero  = CreateFontW(-24, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    g_fH2    = CreateFontW(-16, 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    g_fUI    = CreateFontW(-14, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    g_fSmall = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0,
                           CLEARTYPE_QUALITY, 0, L"Microsoft YaHei UI");
    if (!g_fUI) g_fUI = (HFONT)GetStockObject(DEFAULT_GUI_FONT);
    if (!g_fSmall) g_fSmall = g_fUI;
    if (!g_fH2) g_fH2 = g_fUI;

    /* 启动时把上一次的快照复制为备份 */
    if (GetFileAttributesW(SNAP_FILE) != INVALID_FILE_ATTRIBUTES)
        CopyFileW(SNAP_FILE, BAK_FILE, FALSE);

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW | CS_DBLCLKS;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
    wc.hIcon = LoadIconW(NULL, IDI_APPLICATION);
    wc.lpszClassName = L"TodoProClass";
    wc.hbrBackground = NULL;
    if (!RegisterClassExW(&wc)) return 0;

    rc.left = 0; rc.top = 0; rc.right = WIN_W; rc.bottom = WIN_H;
    AdjustWindowRectEx(&rc, WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN, FALSE, 0);

    hwnd = CreateWindowExW(0, L"TodoProClass",
                           L"待办任务管理器 v2.0 · 数据结构课程设计",
                           WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                           CW_USEDEFAULT, CW_USEDEFAULT,
                           rc.right - rc.left, rc.bottom - rc.top,
                           NULL, NULL, hInst, NULL);
    if (!hwnd) return 0;

    ShowWindow(hwnd, nShow);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0)) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }

    DeleteObject(g_fHero);
    DeleteObject(g_fH2);
    DeleteObject(g_fUI);
    DeleteObject(g_fSmall);
    return 0;
}
