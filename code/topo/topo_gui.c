/* ============================================================================
   拓扑排序与关键路径（AOV / AOE 网）可视化演示系统  —— 图形窗口版 v2
   ----------------------------------------------------------------------------
   语言   ：纯 C（Win32 API + GDI，无 C++、无第三方图形库）
   编译   ：gcc -std=c11 -Wall -Wextra -O2 -mwindows topo_gui.c -o topo_gui.exe
            -lgdi32 -luser32 -lcomctl32 -lcomdlg32
   ----------------------------------------------------------------------------
   v2 完成的优化：
     1. 全自适应布局（WM_SIZE 动态计算各区矩形，标题裁剪、按钮压缩、最小窗口）
     2. 画布拖拽平移 + 滚轮缩放 + 一键适配视图
     3. 圆角网格画布、鼠标悬浮高亮与参数气泡、动画速度滑块
     4. 自定义输入 AOE 网（内置输入面板 + 合法性校验）
     5. txt 文件打开 / 保存工程
     6. 枚举全部关键路径并在面板列出，点击某条只高亮该路径
     7. 环路检测可视化：环上/环后结点黄色高亮
     8. 导出分析报告（UTF-8 文本）+ 导出画布图片（BMP）
     9. 状态机管理：动画运行中禁用相关按钮，避免重复触发
    10. 分层自动布局（任意图自动算坐标，无需手写位置）
   ============================================================================ */

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#define MAXV        60
#define MAXE        400
#define MAXPATHS    24
#define WORLD_W     1000.0
#define WORLD_H     640.0
#define TIMER_ANIM  1
#define R_WORLD     30.0

/* ------------------------------------------------------------------ 图数据 */
static int  nV = 0, nE = 0;
static int  head[MAXV];
static int  eFrom[MAXE], eTo[MAXE], eW[MAXE], eNext[MAXE];
static int  indeg0[MAXV];
static wchar_t vName[MAXV][8];

/* 布局（世界坐标） */
static double wx[MAXV], wy[MAXV];

/* 视图变换：屏幕 = 画布左上 + 世界*scale + offset */
static double g_scale = 1.0, g_offX = 0, g_offY = 0;
static RECT   g_rcCanvas;

/* 算法结果 */
static int topoOrder[MAXV], topoCnt;
static int ve[MAXV], vl[MAXV];
static int actE[MAXE], actL[MAXE], actSlack[MAXE], actCrit[MAXE];
static int projectTime = 0, criticalValid = 0;
static int cycFlag[MAXV];              /* 环路相关结点 */

/* 关键路径 */
static int paths[MAXPATHS][MAXV];
static int pathLen[MAXPATHS];
static int pathCnt = 0, pathOverflow = 0;
static int selPath = -1;

/* 动画 */
static int ind[MAXV], qBuf[MAXV], qFront = 0, qRear = 0;
static int seqBuf[MAXV], seqCnt = 0;
static int procFlag[MAXV], curVertex = -1, animRunning = 0;
static int autoCrit = 0;
static int g_interval = 700;

/* 状态机 */
enum { ST_IDLE = 0, ST_ANIM, ST_CRIT };
static int g_state = ST_IDLE;

/* 界面 */
static HWND g_hwnd, g_slider, g_edit, g_okBtn, g_cancelBtn;
static HWND g_edU, g_edV, g_edW, g_btnAdd, g_btnDel, g_btnDemo, g_btnClear;
static HWND g_lblU, g_lblV, g_lblW, g_inStatus;
static HWND g_inputCtrls[14];
static int  g_inStatusOK = -1;      /* -1 未知 0 有误 1 正确 */
static HFONT g_font, g_fontBold, g_fontTitle, g_fontSmall;
static int  g_btnLeft = 620;
static int  showTable = 0;
static int  selVertex = -1;
static int  hoverNode = -1, hoverEdge = -1;
static int  g_mouseX = 0, g_mouseY = 0;
static int  g_grid = 1;
static int  g_tblScroll = 0;
static int  g_inputMode = 0;
static int  g_dragging = 0, g_dragMoved = 0;
static int  g_userView = 0;
static int  g_dragStartX = 0, g_dragStartY = 0;
static double g_dragOffX = 0, g_dragOffY = 0;
static wchar_t statusText[512], hintText[512];

/* 路径行点击区 */
static int g_pathRowY[4], g_pathRowIdx[4], g_pathRowCnt = 0;

/* 颜色 */
static const COLORREF C_BG      = RGB(250, 251, 253);
static const COLORREF C_PANEL   = RGB(255, 255, 255);
static const COLORREF C_BORDER  = RGB(216, 222, 232);
static const COLORREF C_TEXT    = RGB(40, 46, 58);
static const COLORREF C_SUB     = RGB(110, 120, 138);
static const COLORREF C_EDGE    = RGB(152, 160, 174);
static const COLORREF C_CRIT    = RGB(214, 48, 48);
static const COLORREF C_OK      = RGB(34, 150, 84);
static const COLORREF C_HL      = RGB(230, 145, 20);
static const COLORREF C_ACCENT  = RGB(43, 108, 210);
static const COLORREF C_GRID    = RGB(238, 241, 246);

/* 控件 ID */
#define IDC_SAMPLE  101
#define IDC_TOPO    102
#define IDC_STEP    103
#define IDC_CRIT    104
#define IDC_TABLE   105
#define IDC_FIT     106
#define IDC_SPEED   107
#define IDC_INPUT_OK     108
#define IDC_INPUT_CANCEL 109
#define IDC_IN_TEXT      110
#define IDC_IN_U         111
#define IDC_IN_V         112
#define IDC_IN_W         113
#define IDC_IN_ADD       114
#define IDC_IN_DEL       115
#define IDC_IN_DEMO      116
#define IDC_IN_CLEAR     117
#define IDC_IN_STATUS    118

/* 菜单 ID */
#define IDM_NEW     201
#define IDM_OPEN    202
#define IDM_SAVE    203
#define IDM_REPORT  204
#define IDM_IMAGE   205
#define IDM_EXIT    206
#define IDM_CYCLE   207
#define IDM_TOPO    210
#define IDM_PAUSE   211
#define IDM_STEP    212
#define IDM_CRIT    213
#define IDM_FULL    214
#define IDM_FIT     220
#define IDM_GRID    221
#define IDM_TABLE   222
#define IDM_SAMPLE  223
#define IDM_HELP    230

/* =========================================================== 图的基本操作 */
static void graphClear(void)
{
    int i;
    nV = 0;
    nE = 0;
    topoCnt = 0;
    criticalValid = 0;
    projectTime = 0;
    pathCnt = 0;
    selPath = -1;
    selVertex = -1;
    g_tblScroll = 0;
    for (i = 0; i < MAXV; i++) { head[i] = -1; indeg0[i] = 0; cycFlag[i] = 0; }
}

static void graphInit(int n)
{
    int i;
    graphClear();
    nV = (n > MAXV) ? MAXV : n;
    for (i = 0; i < nV; i++) swprintf(vName[i], 8, L"V%d", i + 1);
}

static void addEdge(int u, int v, int w)
{
    if (nE >= MAXE) return;
    eFrom[nE] = u;
    eTo[nE] = v;
    eW[nE] = w;
    eNext[nE] = head[u];
    head[u] = nE;
    indeg0[v]++;
    nE++;
}

static void buildSample(void)
{
    graphInit(9);
    addEdge(0, 1, 6);
    addEdge(0, 2, 4);
    addEdge(0, 3, 5);
    addEdge(1, 4, 1);
    addEdge(2, 4, 1);
    addEdge(3, 5, 2);
    addEdge(4, 6, 9);
    addEdge(4, 7, 7);
    addEdge(5, 7, 4);
    addEdge(6, 8, 2);
    addEdge(7, 8, 4);
}

/* 教学用反例：V2→V3→V4→V2 构成环，用于演示环路检测 */
static void buildCycleSample(void)
{
    graphInit(5);
    addEdge(0, 1, 3);
    addEdge(1, 2, 2);
    addEdge(2, 3, 4);
    addEdge(3, 1, 1);
    addEdge(2, 4, 3);
    addEdge(3, 4, 2);
}

/* ================================================================= 算法 */
static int topoSort(int order[], int *cnt)
{
    int ind2[MAXV], q[MAXV], f = 0, r = 0, i, e, u, v, c = 0;
    for (i = 0; i < nV; i++) ind2[i] = indeg0[i];
    for (i = 0; i < nV; i++) if (ind2[i] == 0) q[r++] = i;
    while (f < r) {
        u = q[f++];
        order[c++] = u;
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (--ind2[v] == 0) q[r++] = v;
        }
    }
    *cnt = c;
    return c == nV;
}

/* 标记环路相关结点：拓扑后仍未输出的结点即处于环上或环的后继 */
static void markCycle(void)
{
    int i;
    for (i = 0; i < nV; i++) cycFlag[i] = 0;
    if (topoSort(topoOrder, &topoCnt)) return;
    for (i = 0; i < nV; i++) {
        int k, found = 0;
        for (k = 0; k < topoCnt; k++) if (topoOrder[k] == i) { found = 1; break; }
        cycFlag[i] = found ? 0 : 1;
    }
}

/* ------- 关键路径枚举 ------- */
static int curPath[MAXV];

static void dfsPath(int u, int depth)
{
    int e, hasNext = 0;

    if (depth >= MAXV - 1) return;
    curPath[depth] = u;

    for (e = head[u]; e != -1; e = eNext[e]) {
        if (actCrit[e]) { hasNext = 1; break; }
    }

    if (!hasNext) {
        if (pathCnt < MAXPATHS) {
            memcpy(paths[pathCnt], curPath, (size_t)(depth + 1) * sizeof(int));
            pathLen[pathCnt] = depth + 1;
            pathCnt++;
        } else {
            pathOverflow = 1;
        }
        return;
    }

    for (e = head[u]; e != -1; e = eNext[e]) {
        if (actCrit[e]) dfsPath(eTo[e], depth + 1);
    }
}

static void enumPaths(void)
{
    int i;
    pathCnt = 0;
    pathOverflow = 0;
    for (i = 0; i < nV; i++) {
        if (indeg0[i] == 0 && ve[i] == 0 && vl[i] == 0) dfsPath(i, 0);
    }
    if (pathCnt == 0 && nV > 0) {
        /* 退化情况：取 ve 最小的关键事件作为起点 */
        for (i = 0; i < nV; i++) {
            if (ve[i] == vl[i] && ve[i] == 0) { dfsPath(i, 0); break; }
        }
    }
}

static int computeCritical(void)
{
    int i, e, u, v;

    if (nV == 0) return 0;
    if (!topoSort(topoOrder, &topoCnt)) {
        criticalValid = 0;
        markCycle();
        return 0;
    }
    markCycle();

    for (i = 0; i < nV; i++) ve[i] = 0;
    for (i = 0; i < topoCnt; i++) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (ve[u] + eW[e] > ve[v]) ve[v] = ve[u] + eW[e];
        }
    }

    projectTime = 0;
    for (i = 0; i < nV; i++) if (ve[i] > projectTime) projectTime = ve[i];

    for (i = 0; i < nV; i++) vl[i] = projectTime;
    for (i = topoCnt - 1; i >= 0; i--) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (vl[v] - eW[e] < vl[u]) vl[u] = vl[v] - eW[e];
        }
    }

    for (e = 0; e < nE; e++) {
        actE[e] = ve[eFrom[e]];
        actL[e] = vl[eTo[e]] - eW[e];
        actSlack[e] = actL[e] - actE[e];
        actCrit[e] = (actSlack[e] == 0);
    }

    criticalValid = 1;
    enumPaths();
    return 1;
}

/* ============================================================= 自动布局 */
static void layoutGraph(void)
{
    int i, e, u, cnt[MAXV], idx[MAXV], layer[MAXV], maxL = 0;
    double left = 70.0, top = 70.0, width, avail;

    if (nV == 0) return;

    if (!topoSort(topoOrder, &topoCnt)) {          /* 有环：圆环布局 */
        double R = (WORLD_H < WORLD_W ? WORLD_H : WORLD_W) / 2 - 90;
        for (i = 0; i < nV; i++) {
            double a = 6.28318530718 * i / nV - 1.5707963;
            wx[i] = WORLD_W / 2 + R * cos(a);
            wy[i] = WORLD_H / 2 + R * sin(a);
        }
        return;
    }

    for (i = 0; i < nV; i++) { layer[i] = 0; cnt[i] = 0; idx[i] = 0; }
    for (i = 0; i < topoCnt; i++) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            if (layer[u] + 1 > layer[eTo[e]]) layer[eTo[e]] = layer[u] + 1;
        }
    }
    for (i = 0; i < nV; i++) if (layer[i] > maxL) maxL = layer[i];
    for (i = 0; i < nV; i++) cnt[layer[i]]++;

    width = WORLD_W - 2 * left;
    avail = WORLD_H - 2 * top;

    for (i = 0; i < nV; i++) {
        int L = layer[i];
        int k = idx[L]++;
        wx[i] = (maxL == 0) ? (WORLD_W / 2) : (left + width * L / maxL);
        wy[i] = top + avail * (k + 1) / (cnt[L] + 1);
    }
}

/* ============================================================= 绘图工具 */
static void textAt(HDC hdc, int x, int y, const wchar_t *s, COLORREF c, HFONT f)
{
    HGDIOBJ old = SelectObject(hdc, f);
    SetTextColor(hdc, c);
    SetBkMode(hdc, TRANSPARENT);
    TextOutW(hdc, x, y, s, (int)wcslen(s));
    SelectObject(hdc, old);
}

static void textCenter(HDC hdc, RECT rc, const wchar_t *s, COLORREF c, HFONT f)
{
    HGDIOBJ old = SelectObject(hdc, f);
    SetTextColor(hdc, c);
    SetBkMode(hdc, TRANSPARENT);
    DrawTextW(hdc, s, -1, &rc, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
    SelectObject(hdc, old);
}

static void fillRect(HDC hdc, RECT rc, COLORREF c)
{
    HBRUSH br = CreateSolidBrush(c);
    FillRect(hdc, &rc, br);
    DeleteObject(br);
}

static void roundPanel(HDC hdc, RECT rc, COLORREF fill, COLORREF border)
{
    HBRUSH br = CreateSolidBrush(fill);
    HPEN pen = CreatePen(PS_SOLID, 1, border);
    HGDIOBJ ob = SelectObject(hdc, br);
    HGDIOBJ op = SelectObject(hdc, pen);
    RoundRect(hdc, rc.left, rc.top, rc.right, rc.bottom, 14, 14);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);
}

/* 视图变换 */
static int sxOf(double x) { return g_rcCanvas.left + (int)(x * g_scale + g_offX); }
static int syOf(double y) { return g_rcCanvas.top + (int)(y * g_scale + g_offY); }
static double invX(int px) { return ((double)px - g_rcCanvas.left - g_offX) / g_scale; }
static double invY(int py) { return ((double)py - g_rcCanvas.top - g_offY) / g_scale; }

static void fitView(void)
{
    int cw = g_rcCanvas.right - g_rcCanvas.left;
    int ch = g_rcCanvas.bottom - g_rcCanvas.top;
    double s1, s2;

    if (cw < 50 || ch < 50) return;
    s1 = (cw - 80.0) / WORLD_W;
    s2 = (ch - 80.0) / WORLD_H;
    g_scale = (s1 < s2) ? s1 : s2;
    if (g_scale < 0.25) g_scale = 0.25;
    if (g_scale > 3.0) g_scale = 3.0;
    g_offX = (cw - WORLD_W * g_scale) / 2.0;
    g_offY = (ch - WORLD_H * g_scale) / 2.0;
}

static double distToSeg(double px, double py, double x1, double y1, double x2, double y2)
{
    double dx = x2 - x1, dy = y2 - y1;
    double l2 = dx * dx + dy * dy, t, qx, qy;
    if (l2 < 1e-9) return sqrt((px - x1) * (px - x1) + (py - y1) * (py - y1));
    t = ((px - x1) * dx + (py - y1) * dy) / l2;
    if (t < 0) t = 0;
    if (t > 1) t = 1;
    qx = x1 + t * dx;
    qy = y1 + t * dy;
    return sqrt((px - qx) * (px - qx) + (py - qy) * (py - qy));
}

static void drawArrowS(HDC hdc, int x1, int y1, int x2, int y2,
                       COLORREF col, int thick, int r1, int r2, int headLen)
{
    double dx = (double)(x2 - x1), dy = (double)(y2 - y1);
    double len = sqrt(dx * dx + dy * dy);
    double ux, uy, a = 0.42;
    int sx, sy, ex, ey, hx1, hy1, hx2, hy2;
    HPEN pen;
    HGDIOBJ op;

    if (len < 1.0) return;
    ux = dx / len; uy = dy / len;
    sx = (int)(x1 + ux * r1); sy = (int)(y1 + uy * r1);
    ex = (int)(x2 - ux * r2); ey = (int)(y2 - uy * r2);

    pen = CreatePen(PS_SOLID, thick, col);
    op = SelectObject(hdc, pen);
    MoveToEx(hdc, sx, sy, NULL);
    LineTo(hdc, ex, ey);

    hx1 = (int)(ex - ux * headLen * cos(a) + uy * headLen * sin(a));
    hy1 = (int)(ey - uy * headLen * cos(a) - ux * headLen * sin(a));
    hx2 = (int)(ex - ux * headLen * cos(a) - uy * headLen * sin(a));
    hy2 = (int)(ey - uy * headLen * cos(a) + ux * headLen * sin(a));
    MoveToEx(hdc, hx1, hy1, NULL);
    LineTo(hdc, ex, ey);
    LineTo(hdc, hx2, hy2);

    SelectObject(hdc, op);
    DeleteObject(pen);
}

/* 边中点标注权值 */
static void drawWeightS(HDC hdc, int x1, int y1, int x2, int y2, int w,
                        COLORREF fg, COLORREF bg)
{
    double dx = (double)(x2 - x1), dy = (double)(y2 - y1);
    double len = sqrt(dx * dx + dy * dy);
    int mx, my, tw;
    wchar_t buf[16];
    RECT rc;
    SIZE sz;

    if (len < 1.0) return;
    mx = (x1 + x2) / 2 - (int)(dy / len * 16);
    my = (y1 + y2) / 2 + (int)(dx / len * 16);
    swprintf(buf, 16, L"%d", w);

    SelectObject(hdc, g_fontSmall);
    GetTextExtentPoint32W(hdc, buf, (int)wcslen(buf), &sz);
    tw = sz.cx + 10;
    rc.left = mx - tw / 2;
    rc.top = my - 9;
    rc.right = mx + tw / 2;
    rc.bottom = my + 10;
    fillRect(hdc, rc, bg);
    textCenter(hdc, rc, buf, fg, g_fontSmall);
}

/* 结点状态：0 普通 1 可开工 2 已处理 3 当前 4 关键 5 环路 6 悬浮 */
static int nodeState(int i)
{
    if (g_state == ST_CRIT && criticalValid) {
        if (selPath >= 0) {
            int k, onPath = 0;
            for (k = 0; k < pathLen[selPath]; k++) if (paths[selPath][k] == i) { onPath = 1; break; }
            if (onPath) return 4;
            return (i == hoverNode) ? 6 : 0;
        }
        return (ve[i] == vl[i]) ? 4 : ((i == hoverNode) ? 6 : 0);
    }
    if (g_state == ST_ANIM) {
        if (animRunning && i == curVertex) return 3;
        if (procFlag[i]) return 2;
        if (animRunning && ind[i] == 0) return 1;
    }
    if (cycFlag[i]) return 5;
    if (i == hoverNode) return 6;
    if (i == selVertex) return 3;
    return 0;
}

static void drawNodeS(HDC hdc, int i)
{
    int st = nodeState(i);
    COLORREF fill = RGB(240, 243, 249), border = RGB(96, 108, 130), tc = C_TEXT;
    int thick = 2, r = (int)(R_WORLD * g_scale);
    int cx = sxOf(wx[i]), cy = syOf(wy[i]);
    RECT rc;
    HBRUSH br;
    HPEN pen;
    HGDIOBJ ob, op;

    if (r < 12) r = 12;
    if (r > 46) r = 46;

    switch (st) {
    case 1: fill = RGB(222, 245, 228); border = RGB(40, 150, 90); break;
    case 2: fill = RGB(226, 231, 240); border = RGB(148, 158, 176); break;
    case 3: fill = RGB(255, 240, 205); border = C_HL; thick = 3; break;
    case 4: fill = RGB(255, 229, 229); border = C_CRIT; tc = RGB(160, 24, 24); thick = 3; break;
    case 5: fill = RGB(255, 246, 214); border = RGB(214, 158, 20); thick = 3; break;
    case 6: fill = RGB(232, 240, 255); border = C_ACCENT; thick = 3; break;
    default: break;
    }

    br = CreateSolidBrush(fill);
    pen = CreatePen(PS_SOLID, thick, border);
    ob = SelectObject(hdc, br);
    op = SelectObject(hdc, pen);
    Ellipse(hdc, cx - r, cy - r, cx + r, cy + r);
    SelectObject(hdc, ob);
    SelectObject(hdc, op);
    DeleteObject(br);
    DeleteObject(pen);

    SetRect(&rc, cx - r, cy - 9, cx + r, cy + 9);
    textCenter(hdc, rc, vName[i], tc, g_fontBold);

    if (g_state == ST_ANIM && r >= 20) {
        wchar_t buf[24];
        swprintf(buf, 24, L"入度%d", ind[i]);
        SetRect(&rc, cx - 44, cy + r + 1, cx + 44, cy + r + 17);
        textCenter(hdc, rc, buf, (ind[i] == 0) ? C_OK : C_SUB, g_fontSmall);
    } else if (g_state == ST_CRIT && criticalValid && r >= 20) {
        wchar_t buf[32];
        swprintf(buf, 32, L"%d/%d", ve[i], vl[i]);
        SetRect(&rc, cx - 44, cy + r + 1, cx + 44, cy + r + 17);
        textCenter(hdc, rc, buf, C_SUB, g_fontSmall);
    }
}

/* ============================================================ 画布绘制 */
static int edgeOnSelPath(int e)
{
    int k;
    if (selPath < 0 || selPath >= pathCnt) return 0;
    for (k = 0; k + 1 < pathLen[selPath]; k++) {
        if (paths[selPath][k] == eFrom[e] && paths[selPath][k + 1] == eTo[e]) return 1;
    }
    return 0;
}

static void drawCanvas(HDC hdc)
{
    int i, e;
    RECT rc = g_rcCanvas;
    HRGN rgn;
    int save;

    roundPanel(hdc, rc, RGB(255, 255, 255), C_BORDER);

    save = SaveDC(hdc);
    rgn = CreateRectRgn(rc.left + 2, rc.top + 2, rc.right - 2, rc.bottom - 2);
    SelectClipRgn(hdc, rgn);
    DeleteObject(rgn);

    /* 网格 */
    if (g_grid) {
        HPEN pen = CreatePen(PS_DOT, 1, C_GRID);
        HGDIOBJ op = SelectObject(hdc, pen);
        int x, y;
        double step = 40.0 * g_scale;
        int startX = rc.left + (int)fmod(g_offX, step);
        int startY = rc.top + (int)fmod(g_offY, step);
        if (step >= 12) {
            for (x = startX; x < rc.right; x += (int)step) {
                MoveToEx(hdc, x, rc.top + 2, NULL);
                LineTo(hdc, x, rc.bottom - 2);
            }
            for (y = startY; y < rc.bottom; y += (int)step) {
                MoveToEx(hdc, rc.left + 2, y, NULL);
                LineTo(hdc, rc.right - 2, y);
            }
        }
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    /* 边 */
    for (e = 0; e < nE; e++) {
        int u = eFrom[e], v = eTo[e];
        int x1 = sxOf(wx[u]), y1 = syOf(wy[u]);
        int x2 = sxOf(wx[v]), y2 = syOf(wy[v]);
        int r = (int)(R_WORLD * g_scale);
        int isCrit = (criticalValid && actCrit[e]);
        int useRed = 0;
        COLORREF col = C_EDGE;
        int thick = 2;

        if (r < 12) r = 12;

        if (g_state == ST_CRIT && isCrit) {
            useRed = 1;
            if (selPath >= 0) useRed = edgeOnSelPath(e);
        }
        if (useRed) { col = C_CRIT; thick = 3; }
        else if (g_state == ST_ANIM && procFlag[u]) col = RGB(126, 196, 156);
        if (e == hoverEdge) { col = (col == C_EDGE) ? C_ACCENT : col; thick = thick < 3 ? 3 : thick; }

        drawArrowS(hdc, x1, y1, x2, y2, col, thick, r, r + 2,
                   (int)(13 * g_scale) < 8 ? 8 : (int)(13 * g_scale));
        drawWeightS(hdc, x1, y1, x2, y2, eW[e],
                    useRed ? C_CRIT : RGB(88, 98, 116), RGB(255, 255, 255));
    }

    /* 结点 */
    for (i = 0; i < nV; i++) drawNodeS(hdc, i);

    /* 图例 */
    {
        const wchar_t *lg[4] = { L"可开工", L"关键事件", L"当前处理", L"环路结点" };
        COLORREF lc[4] = { C_OK, C_CRIT, C_HL, RGB(214, 158, 20) };
        int k;
        for (k = 0; k < 4; k++) {
            RECT dot;
            HBRUSH br;
            dot.left = rc.left + 16 + k * 104;
            dot.top = rc.top + 12;
            dot.right = dot.left + 9;
            dot.bottom = dot.top + 9;
            br = CreateSolidBrush(lc[k]);
            FillRect(hdc, &dot, br);
            DeleteObject(br);
            textAt(hdc, dot.right + 5, dot.top - 4, lg[k], C_SUB, g_fontSmall);
        }
    }

    /* 悬浮气泡 */
    if (!showTable && !g_inputMode && (hoverNode >= 0 || hoverEdge >= 0)) {
        wchar_t tip[256];
        RECT box;
        SIZE sz;
        int tw;

        if (hoverNode >= 0) {
            if (criticalValid)
                swprintf(tip, 256, L"%s   入度 %d   出度?  ve=%d  vl=%d  余量=%d",
                         vName[hoverNode], indeg0[hoverNode], ve[hoverNode], vl[hoverNode],
                         vl[hoverNode] - ve[hoverNode]);
            else
                swprintf(tip, 256, L"%s   入度 %d", vName[hoverNode], indeg0[hoverNode]);
        } else {
            int e = hoverEdge;
            if (criticalValid)
                swprintf(tip, 256, L"a%d：%s→%s  工期 %d  e=%d l=%d 余量=%d %s",
                         e + 1, vName[eFrom[e]], vName[eTo[e]], eW[e],
                         actE[e], actL[e], actSlack[e], actCrit[e] ? L"（关键）" : L"");
            else
                swprintf(tip, 256, L"a%d：%s→%s  工期 %d",
                         e + 1, vName[eFrom[e]], vName[eTo[e]], eW[e]);
        }

        SelectObject(hdc, g_fontSmall);
        GetTextExtentPoint32W(hdc, tip, (int)wcslen(tip), &sz);
        tw = sz.cx + 36;
        box.left = g_mouseX + 14;
        box.top = g_mouseY + 18;
        box.right = box.left + tw;
        box.bottom = box.top + 26;
        if (box.right > rc.right - 6) { box.right = rc.right - 6; box.left = box.right - tw; }
        if (box.bottom > rc.bottom - 6) { box.bottom = rc.bottom - 6; box.top = box.bottom - 26; }
        fillRect(hdc, box, RGB(45, 52, 66));
        textCenter(hdc, box, tip, RGB(255, 255, 255), g_fontSmall);
    }

    RestoreDC(hdc, save);
}

/* ============================================================ 右侧面板 */
static void sepLine(HDC hdc, int x1, int x2, int y)
{
    HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
    HGDIOBJ op = SelectObject(hdc, pen);
    MoveToEx(hdc, x1, y, NULL);
    LineTo(hdc, x2, y);
    SelectObject(hdc, op);
    DeleteObject(pen);
}

static void drawPanel(HDC hdc, RECT panel)
{
    wchar_t buf[256];
    int y, i, bottomBoxTop, evStart, rows, maxRows, pathTop, pathAvail;
    int c1, c2, c3, c4;

    roundPanel(hdc, panel, C_PANEL, C_BORDER);

    y = panel.top + 14;
    textAt(hdc, panel.left + 16, y, L"工程概况", C_ACCENT, g_fontTitle);
    y += 30;

    swprintf(buf, 256, L"事件 %d 个    活动 %d 条", nV, nE);
    textAt(hdc, panel.left + 16, y, buf, C_TEXT, g_font);
    y += 22;

    if (criticalValid) {
        swprintf(buf, 256, L"最短总工期：%d", projectTime);
        textAt(hdc, panel.left + 16, y, buf, C_CRIT, g_fontBold);
    } else {
        textAt(hdc, panel.left + 16, y, L"最短总工期：待计算", C_SUB, g_font);
    }
    y += 24;

    sepLine(hdc, panel.left + 16, panel.right - 16, y);
    y += 14;

    bottomBoxTop = panel.bottom - 96;
    if (bottomBoxTop < y + 160) bottomBoxTop = y + 160;

    /* ---- 事件参数表 ---- */
    evStart = y + 24 + 20;                       /* 标题行 + 表头行之后 */
    rows = (bottomBoxTop - evStart - 132) / 19;
    if (rows > 12) rows = 12;
    if (rows < 2) rows = 2;
    if (nV > 0 && rows > nV) rows = nV;

    textAt(hdc, panel.left + 16, y, L"事件时间参数", C_ACCENT, g_fontBold);
    {
        wchar_t s[32];
        RECT tr;
        if (nV > 0) {
            int last = g_tblScroll + rows;
            if (last > nV) last = nV;
            swprintf(s, 32, L"%d-%d / %d", g_tblScroll + 1, last, nV);
            SetRect(&tr, panel.right - 130, y, panel.right - 16, y + 18);
            textCenter(hdc, tr, s, C_SUB, g_fontSmall);
        }
    }
    y += 24;

    c1 = panel.left + 16; c2 = panel.left + 84;
    c3 = panel.left + 142; c4 = panel.left + 200;
    textAt(hdc, c1, y, L"事件", C_SUB, g_fontSmall);
    textAt(hdc, c2, y, L"ve", C_SUB, g_fontSmall);
    textAt(hdc, c3, y, L"vl", C_SUB, g_fontSmall);
    textAt(hdc, c4, y, L"关键", C_SUB, g_fontSmall);
    y += 20;

    for (i = g_tblScroll; i < nV && i < g_tblScroll + rows; i++) {
        COLORREF cc = (criticalValid && ve[i] == vl[i]) ? C_CRIT : C_TEXT;
        textAt(hdc, c1, y, vName[i], cc, g_fontSmall);
        if (criticalValid) {
            swprintf(buf, 256, L"%d", ve[i]); textAt(hdc, c2, y, buf, cc, g_fontSmall);
            swprintf(buf, 256, L"%d", vl[i]); textAt(hdc, c3, y, buf, cc, g_fontSmall);
            textAt(hdc, c4, y, (ve[i] == vl[i]) ? L"是" : L"—", cc, g_fontSmall);
        } else {
            textAt(hdc, c2, y, L"—", C_SUB, g_fontSmall);
            textAt(hdc, c3, y, L"—", C_SUB, g_fontSmall);
            textAt(hdc, c4, y, L"—", C_SUB, g_fontSmall);
        }
        y += 19;
    }
    pathTop = y + 10;
    if (nV > rows) {
        textAt(hdc, c1, y + 1, L"滚轮可翻页查看更多事件", C_SUB, g_fontSmall);
        pathTop = y + 26;
    }
    if (pathTop > bottomBoxTop - 100) pathTop = bottomBoxTop - 100;

    /* ---- 关键路径 ---- */
    y = pathTop;
    sepLine(hdc, panel.left + 16, panel.right - 16, y - 6);
    {
        wchar_t s[64];
        swprintf(s, 64, L"关键路径（共 %d 条）", pathCnt);
        textAt(hdc, panel.left + 16, y, criticalValid ? s : L"关键路径", C_ACCENT, g_fontBold);
    }
    y += 26;

    g_pathRowCnt = 0;
    pathAvail = bottomBoxTop - 8 - y;
    maxRows = pathAvail / 40;
    if (maxRows > 4) maxRows = 4;
    if (maxRows < 0) maxRows = 0;

    if (criticalValid && pathCnt > 0) {
        for (i = 0; i < pathCnt && i < maxRows; i++) {
            RECT row, tr;
            int k;
            wchar_t line[220], head[64];

            row.left = panel.left + 12;
            row.right = panel.right - 12;
            row.top = y - 2;
            row.bottom = y + 36;

            if (i == selPath) roundPanel(hdc, row, RGB(255, 236, 236), C_CRIT);

            line[0] = 0;
            for (k = 0; k < pathLen[i]; k++) {
                wcscat(line, vName[paths[i][k]]);
                if (k < pathLen[i] - 1) wcscat(line, L"→");
            }
            swprintf(head, 64, L"路径%d  (总工期 %d)", i + 1, projectTime);
            textAt(hdc, row.left + 6, y, head, (i == selPath) ? C_CRIT : C_TEXT, g_fontSmall);

            SetRect(&tr, row.left + 8, y + 17, row.right - 6, y + 33);
            {
                HGDIOBJ old = SelectObject(hdc, g_fontSmall);
                SetTextColor(hdc, C_SUB);
                SetBkMode(hdc, TRANSPARENT);
                DrawTextW(hdc, line, -1, &tr, DT_LEFT | DT_SINGLELINE | DT_END_ELLIPSIS);
                SelectObject(hdc, old);
            }

            g_pathRowY[g_pathRowCnt] = y;
            g_pathRowIdx[g_pathRowCnt] = i;
            g_pathRowCnt++;
            y += 40;
        }
        if (pathCnt > g_pathRowCnt && g_pathRowCnt < maxRows)
            textAt(hdc, panel.left + 18, y, L"（更多路径见导出报告）", C_SUB, g_fontSmall);
        else if (pathCnt > g_pathRowCnt)
            textAt(hdc, panel.left + 18, y, L"（更多路径见导出报告）", C_SUB, g_fontSmall);
        if (y + 18 < bottomBoxTop)
            textAt(hdc, panel.left + 18, y + 4,
                   (selPath >= 0) ? L"已选中某条路径：画布只高亮它" : L"点击路径可单独高亮",
                   (selPath >= 0) ? C_ACCENT : C_SUB, g_fontSmall);
    } else if (criticalValid) {
        textAt(hdc, panel.left + 18, y, L"本网络关键路径枚举为空", C_SUB, g_fontSmall);
    } else {
        textAt(hdc, panel.left + 18, y, L"未计算，先点「关键路径」", C_SUB, g_fontSmall);
    }

    /* ---- 底部：选中结点 ---- */
    {
        RECT box;
        box.left = panel.left + 12;
        box.right = panel.right - 12;
        box.top = bottomBoxTop;
        box.bottom = panel.bottom - 12;
        roundPanel(hdc, box, RGB(244, 247, 252), C_BORDER);
        if (selVertex >= 0 && selVertex < nV) {
            int k = selVertex;
            swprintf(buf, 256, L"事件 %s   入度 %d", vName[k], indeg0[k]);
            textAt(hdc, box.left + 12, box.top + 9, buf, C_TEXT, g_fontBold);
            if (criticalValid) {
                swprintf(buf, 256, L"ve=%d  vl=%d  余量=%d", ve[k], vl[k], vl[k] - ve[k]);
                textAt(hdc, box.left + 12, box.top + 33, buf, C_SUB, g_fontSmall);
                textAt(hdc, box.left + 12, box.top + 53,
                       (ve[k] == vl[k]) ? L"关键事件：不能拖延" : L"非关键事件：有缓冲",
                       (ve[k] == vl[k]) ? C_CRIT : C_SUB, g_fontSmall);
            } else {
                textAt(hdc, box.left + 12, box.top + 33, L"尚未计算时间参数", C_SUB, g_fontSmall);
            }
        } else {
            textAt(hdc, box.left + 12, box.top + 12, L"未选中结点", C_SUB, g_fontSmall);
            textAt(hdc, box.left + 12, box.top + 36, L"点击结点看参数 / 拖拽画布平移", C_SUB, g_fontSmall);
            textAt(hdc, box.left + 12, box.top + 56, L"滚轮缩放；「视图」可复位", C_SUB, g_fontSmall);
        }
    }
}

/* ========================================================== 活动参数浮层 */
static void drawTableOverlay(HDC hdc, int w, int h)
{
    RECT box, rc, cell;
    int e, y, i;
    int cols[8];
    wchar_t buf[64];
    const wchar_t *hdr[8] = { L"活动", L"起点", L"终点", L"工期", L"最早e", L"最迟l", L"余量", L"关键" };

    box.left = w / 2 - 340;
    box.right = w / 2 + 340;
    box.top = h / 2 - 230;
    box.bottom = h / 2 + 230;
    if (box.top < 70) box.top = 70;

    roundPanel(hdc, box, RGB(255, 255, 255), C_ACCENT);

    rc = box;
    textAt(hdc, rc.left + 22, rc.top + 16,
           L"活动时间参数表（余量 = 0 即关键活动）", C_ACCENT, g_fontBold);

    cols[0] = box.left + 22;
    cols[1] = box.left + 100;
    cols[2] = box.left + 186;
    cols[3] = box.left + 272;
    cols[4] = box.left + 348;
    cols[5] = box.left + 428;
    cols[6] = box.left + 508;
    cols[7] = box.left + 586;

    y = box.top + 54;
    for (i = 0; i < 8; i++) textAt(hdc, cols[i], y, hdr[i], C_SUB, g_fontSmall);
    y += 20;

    {
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(hdc, pen);
        MoveToEx(hdc, box.left + 18, y - 2, NULL);
        LineTo(hdc, box.right - 18, y - 2);
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    for (e = 0; e < nE && e < 18; e++) {
        COLORREF cc = (criticalValid && actCrit[e]) ? C_CRIT : C_TEXT;
        swprintf(buf, 64, L"a%d", e + 1);
        textAt(hdc, cols[0], y, buf, cc, g_fontSmall);
        textAt(hdc, cols[1], y, vName[eFrom[e]], cc, g_fontSmall);
        textAt(hdc, cols[2], y, vName[eTo[e]], cc, g_fontSmall);
        swprintf(buf, 64, L"%d", eW[e]);
        textAt(hdc, cols[3], y, buf, cc, g_fontSmall);
        if (criticalValid) {
            swprintf(buf, 64, L"%d", actE[e]);  textAt(hdc, cols[4], y, buf, cc, g_fontSmall);
            swprintf(buf, 64, L"%d", actL[e]);  textAt(hdc, cols[5], y, buf, cc, g_fontSmall);
            swprintf(buf, 64, L"%d", actSlack[e]); textAt(hdc, cols[6], y, buf, cc, g_fontSmall);
            textAt(hdc, cols[7], y, actCrit[e] ? L"是 ★" : L"否", cc, g_fontSmall);
        } else {
            textAt(hdc, cols[4], y, L"—", C_SUB, g_fontSmall);
            textAt(hdc, cols[5], y, L"—", C_SUB, g_fontSmall);
            textAt(hdc, cols[6], y, L"—", C_SUB, g_fontSmall);
            textAt(hdc, cols[7], y, L"—", C_SUB, g_fontSmall);
        }
        y += 20;
    }

    cell = box;
    cell.top = box.bottom - 44;
    cell.bottom = box.bottom - 18;
    textCenter(hdc, cell, L"按「参数表」按钮或 Esc 关闭", C_SUB, g_fontSmall);
}

/* =============================================================== 主绘制 */
static void drawStatusBar(HDC hdc, int w, int h)
{
    RECT status = { 16, h - 98, w - 16, h - 14 };
    roundPanel(hdc, status, RGB(255, 255, 255), C_BORDER);
    textAt(hdc, status.left + 14, status.top + 9, statusText[0] ? statusText : L"就绪", C_TEXT, g_font);
    if (hintText[0]) textAt(hdc, status.left + 14, status.top + 38, hintText, C_SUB, g_fontSmall);
}

static void paintAll(HDC hdc, int w, int h)
{
    RECT top;

    fillRect(hdc, (RECT){ 0, 0, w, h }, C_BG);

    /* 顶部条 */
    top = (RECT){ 0, 0, w, 56 };
    fillRect(hdc, top, RGB(255, 255, 255));
    {
        HPEN pen = CreatePen(PS_SOLID, 1, C_BORDER);
        HGDIOBJ op = SelectObject(hdc, pen);
        MoveToEx(hdc, 0, 55, NULL);
        LineTo(hdc, w, 55);
        SelectObject(hdc, op);
        DeleteObject(pen);
    }

    /* 标题（裁剪到工具栏左边界） */
    {
        RECT trc;
        const wchar_t *title = L"拓扑排序与关键路径演示系统";
        HGDIOBJ old = SelectObject(hdc, g_fontTitle);
        trc.left = 18;
        trc.top = 12;
        trc.right = (g_btnLeft > 240) ? (g_btnLeft - 12) : 240;
        trc.bottom = 46;
        SetBkMode(hdc, TRANSPARENT);
        SetTextColor(hdc, C_TEXT);
        DrawTextW(hdc, title, -1, &trc, DT_LEFT | DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS);
        SelectObject(hdc, old);
    }

    /* 编辑模式：整块白纸，不画图，避免控件与画布互相干扰 */
    if (g_inputMode) {
        RECT sheet = { 16, 66, w - 16, h - 106 };
        RECT card;
        int cx = w - 30 - 250;
        roundPanel(hdc, sheet, C_PANEL, C_BORDER);
        textAt(hdc, 30, 74, L"编辑工程数据", C_ACCENT, g_fontTitle);
        textAt(hdc, 30, 98,
               L"格式：第一行「事件数 活动数」，其后每行「起点 终点 工期」，编号从 1 开始；也可以完全用右侧逐条添加。",
               C_SUB, g_fontSmall);

        card.left = cx - 16;
        card.top = 104;
        card.right = cx + 266;
        card.bottom = 452;
        if (card.right > w - 24) card.right = w - 24;
        roundPanel(hdc, card, RGB(246, 249, 254), RGB(212, 225, 244));
        textAt(hdc, cx, 112, L"快捷添加活动", C_ACCENT, g_fontBold);
        textAt(hdc, cx, 430, L"表头数量会随添加自动更新", C_SUB, g_fontSmall);
        drawStatusBar(hdc, w, h);
        return;
    }

    g_rcCanvas = (RECT){ 16, 66, w - 372, h - 112 };
    if (g_rcCanvas.right - g_rcCanvas.left < 120) g_rcCanvas.right = g_rcCanvas.left + 120;
    if (g_rcCanvas.bottom - g_rcCanvas.top < 120) g_rcCanvas.bottom = g_rcCanvas.top + 120;

    drawCanvas(hdc);
    drawPanel(hdc, (RECT){ w - 360, 66, w - 16, h - 112 });
    if (showTable) drawTableOverlay(hdc, w, h);

    drawStatusBar(hdc, w, h);
}

/* ============================================================= 布局与控件 */
typedef struct { int id; const wchar_t *text; HWND h; int w; int base; } TButton;
static TButton g_btn[] = {
    { IDC_SAMPLE, L"载入样例", NULL, 88, 88 },
    { IDC_TOPO,   L"拓扑演示", NULL, 88, 88 },
    { IDC_STEP,   L"单步",     NULL, 60, 60 },
    { IDC_CRIT,   L"关键路径", NULL, 88, 88 },
    { IDC_TABLE,  L"参数表",   NULL, 72, 72 },
    { IDC_FIT,    L"适配视图", NULL, 80, 80 }
};
#define NBTN (int)(sizeof(g_btn) / sizeof(g_btn[0]))

static void createFonts(void)
{
    g_font      = CreateFontW(-16, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"微软雅黑");
    g_fontBold  = CreateFontW(-16, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"微软雅黑");
    g_fontTitle = CreateFontW(-20, 0, 0, 0, FW_BOLD, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"微软雅黑");
    g_fontSmall = CreateFontW(-13, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET,
                              OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                              DEFAULT_PITCH, L"微软雅黑");
}

static void createButtons(HWND hwnd, HINSTANCE inst)
{
    int i;
    for (i = 0; i < NBTN; i++) {
        g_btn[i].h = CreateWindowW(L"BUTTON", g_btn[i].text,
                                   WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON | WS_TABSTOP,
                                   0, 0, g_btn[i].w, 30, hwnd,
                                   (HMENU)(INT_PTR)g_btn[i].id, inst, NULL);
        if (g_btn[i].h) SendMessageW(g_btn[i].h, WM_SETFONT, (WPARAM)g_font, TRUE);
    }

    g_slider = CreateWindowExW(0, TRACKBAR_CLASSW, L"",
                               WS_CHILD | WS_VISIBLE | TBS_HORZ | TBS_NOTICKS,
                               0, 0, 150, 30, hwnd,
                               (HMENU)IDC_SPEED, inst, NULL);
    if (g_slider) {
        SendMessageW(g_slider, TBM_SETRANGE, TRUE, MAKELPARAM(2, 20));
        SendMessageW(g_slider, TBM_SETPOS, TRUE, g_interval / 100);
    }

    /* 输入面板控件（默认隐藏） */
    g_edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                             WS_CHILD | WS_VISIBLE | ES_MULTILINE | ES_AUTOVSCROLL |
                             WS_VSCROLL | ES_WANTRETURN,
                             0, 0, 100, 100, hwnd, (HMENU)IDC_IN_TEXT, inst, NULL);

    g_lblU = CreateWindowW(L"STATIC", L"起点编号", WS_CHILD | WS_VISIBLE | SS_LEFT,
                           0, 0, 100, 16, hwnd, NULL, inst, NULL);
    g_lblV = CreateWindowW(L"STATIC", L"终点编号", WS_CHILD | WS_VISIBLE | SS_LEFT,
                           0, 0, 100, 16, hwnd, NULL, inst, NULL);
    g_lblW = CreateWindowW(L"STATIC", L"工期", WS_CHILD | WS_VISIBLE | SS_LEFT,
                           0, 0, 100, 16, hwnd, NULL, inst, NULL);

    g_edU = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1",
                            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_NUMBER,
                            0, 0, 84, 24, hwnd, (HMENU)IDC_IN_U, inst, NULL);
    g_edV = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"2",
                            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_NUMBER,
                            0, 0, 84, 24, hwnd, (HMENU)IDC_IN_V, inst, NULL);
    g_edW = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"1",
                            WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_NUMBER,
                            0, 0, 84, 24, hwnd, (HMENU)IDC_IN_W, inst, NULL);

    g_btnAdd = CreateWindowW(L"BUTTON", L"＋ 添加这条活动",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             0, 0, 100, 30, hwnd, (HMENU)IDC_IN_ADD, inst, NULL);
    g_btnDel = CreateWindowW(L"BUTTON", L"－ 删除最后一条",
                             WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                             0, 0, 100, 30, hwnd, (HMENU)IDC_IN_DEL, inst, NULL);
    g_btnDemo = CreateWindowW(L"BUTTON", L"填入示例",
                              WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                              0, 0, 100, 28, hwnd, (HMENU)IDC_IN_DEMO, inst, NULL);
    g_btnClear = CreateWindowW(L"BUTTON", L"清空重来",
                               WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                               0, 0, 100, 28, hwnd, (HMENU)IDC_IN_CLEAR, inst, NULL);

    g_inStatus = CreateWindowW(L"STATIC", L"", WS_CHILD | WS_VISIBLE | SS_LEFT,
                               0, 0, 200, 20, hwnd, (HMENU)IDC_IN_STATUS, inst, NULL);

    g_okBtn = CreateWindowW(L"BUTTON", L"确定生成",
                            WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                            0, 0, 100, 30, hwnd, (HMENU)IDC_INPUT_OK, inst, NULL);
    g_cancelBtn = CreateWindowW(L"BUTTON", L"取消",
                                WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
                                0, 0, 90, 30, hwnd, (HMENU)IDC_INPUT_CANCEL, inst, NULL);

    {
        HFONT f = g_fontSmall;
        HWND arr[13];
        int k;
        arr[0] = g_edit; arr[1] = g_okBtn; arr[2] = g_cancelBtn;
        arr[3] = g_edU; arr[4] = g_edV; arr[5] = g_edW;
        arr[6] = g_btnAdd; arr[7] = g_btnDel; arr[8] = g_btnDemo; arr[9] = g_btnClear;
        arr[10] = g_lblU; arr[11] = g_lblV; arr[12] = g_lblW;
        for (k = 0; k < 13; k++) if (arr[k]) SendMessageW(arr[k], WM_SETFONT, (WPARAM)(k == 0 ? g_font : f), TRUE);
        if (g_inStatus) SendMessageW(g_inStatus, WM_SETFONT, (WPARAM)g_fontSmall, TRUE);
    }

    g_inputCtrls[0] = g_edit;       g_inputCtrls[1] = g_okBtn;   g_inputCtrls[2] = g_cancelBtn;
    g_inputCtrls[3] = g_edU;        g_inputCtrls[4] = g_edV;     g_inputCtrls[5] = g_edW;
    g_inputCtrls[6] = g_btnAdd;     g_inputCtrls[7] = g_btnDel;  g_inputCtrls[8] = g_btnDemo;
    g_inputCtrls[9] = g_btnClear;   g_inputCtrls[10] = g_lblU;   g_inputCtrls[11] = g_lblV;
    g_inputCtrls[12] = g_lblW;      g_inputCtrls[13] = g_inStatus;

    for (i = 0; i < 14; i++) if (g_inputCtrls[i]) ShowWindow(g_inputCtrls[i], SW_HIDE);
}

static void moveControls(int clientW, int clientH)
{
    int i, x, total = 0, avail, sum = 0;

    for (i = 0; i < NBTN; i++) {
        g_btn[i].w = g_btn[i].base;
        total += g_btn[i].w + 6;
        sum += g_btn[i].w;
    }
    total += 150 + 8 + 40;                 /* 滑块 + 标签 */

    avail = clientW - 16 - 250;
    if (total > avail && avail > 200) {
        int all = sum + 6 * NBTN;
        total = 150 + 48;
        for (i = 0; i < NBTN; i++) {
            g_btn[i].w = g_btn[i].base * avail / (all + 198);
            if (g_btn[i].w < 48) g_btn[i].w = 48;
            total += g_btn[i].w + 6;
        }
    }

    x = clientW - total - 16;
    if (x < 250) x = 250;
    g_btnLeft = x;

    for (i = 0; i < NBTN; i++) {
        MoveWindow(g_btn[i].h, x, 14, g_btn[i].w, 30, TRUE);
        x += g_btn[i].w + 6;
    }
    MoveWindow(g_slider, x, 10, 150, 34, TRUE);
    x += 156;

    /* 输入面板：左侧文本框 + 右侧快捷添加区，覆盖画布 */
    if (g_edit) {
        int x0 = 30, y0 = 148;
        int totalW = clientW - 60;
        int sideW = 250;
        int leftW = totalW - sideW - 30;
        int hh = clientH - 148 - 140;
        int sx, sy;

        if (leftW < 260) leftW = 260;
        if (hh < 140) hh = 140;

        MoveWindow(g_edit, x0, y0, leftW, hh, TRUE);
        MoveWindow(g_okBtn, x0, y0 + hh + 10, 110, 30, TRUE);
        MoveWindow(g_cancelBtn, x0 + 120, y0 + hh + 10, 90, 30, TRUE);
        MoveWindow(g_inStatus, x0 + 228, y0 + hh + 16, leftW - 228, 20, TRUE);

        sx = x0 + leftW + 30;
        sy = y0;

        MoveWindow(g_lblU, sx, sy, sideW, 16, TRUE);
        MoveWindow(g_edU, sx, sy + 18, 100, 26, TRUE);
        sy += 54;

        MoveWindow(g_lblV, sx, sy, sideW, 16, TRUE);
        MoveWindow(g_edV, sx, sy + 18, 100, 26, TRUE);
        sy += 54;

        MoveWindow(g_lblW, sx, sy, sideW, 16, TRUE);
        MoveWindow(g_edW, sx, sy + 18, 100, 26, TRUE);
        sy += 58;

        MoveWindow(g_btnAdd, sx, sy, sideW, 32, TRUE);
        sy += 42;
        MoveWindow(g_btnDel, sx, sy, sideW, 32, TRUE);
        sy += 42;
        MoveWindow(g_btnDemo, sx, sy, (sideW - 8) / 2, 30, TRUE);
        MoveWindow(g_btnClear, sx + (sideW - 8) / 2 + 8, sy, (sideW - 8) / 2, 30, TRUE);
    }
}

static void updateButtonState(void)
{
    int anim = (g_state == ST_ANIM);
    EnableWindow(GetDlgItem(g_hwnd, IDC_TOPO), !anim);
    EnableWindow(GetDlgItem(g_hwnd, IDC_CRIT), !anim);
    EnableWindow(GetDlgItem(g_hwnd, IDC_SAMPLE), !anim);
    EnableWindow(g_slider, 1);
}

/* =============================================================== 动画逻辑 */
static void seqToStr(wchar_t *dst, int cap)
{
    int k, lim = (seqCnt > 20) ? 20 : seqCnt;
    dst[0] = 0;
    for (k = 0; k < lim; k++) {
        wcscat(dst, vName[seqBuf[k]]);
        if (k < lim - 1) wcscat(dst, L" → ");
        if ((int)wcslen(dst) > cap - 16) break;
    }
    if (seqCnt > lim) wcscat(dst, L" → …");
}

static void animReset(void)
{
    int i;
    for (i = 0; i < nV; i++) { ind[i] = indeg0[i]; procFlag[i] = 0; }
    qFront = qRear = 0;
    seqCnt = 0;
    curVertex = -1;
    for (i = 0; i < nV; i++) if (ind[i] == 0) qBuf[qRear++] = i;
}

static void animStart(void)
{
    if (nV == 0) { wcscpy(statusText, L"当前没有工程网络"); return; }

    if (!topoSort(topoOrder, &topoCnt)) {
        markCycle();
        g_state = ST_IDLE;
        animRunning = 0;
        wcscpy(statusText, L"检测到环路：黄色结点处于环上或环的后继，无法拓扑排序");
        wcscpy(hintText, L"请修改活动依赖关系，或打开「文件 → 新建工程」重新输入");
        KillTimer(g_hwnd, TIMER_ANIM);
        updateButtonState();
        return;
    }

    criticalValid = 0;
    pathCnt = 0;
    selPath = -1;
    selVertex = -1;
    animReset();
    animRunning = 1;
    g_state = ST_ANIM;
    swprintf(statusText, 512, L"拓扑排序开始：初始入度为 0 的事件 %d 个", qRear);
    wcscpy(hintText, L"每步取出一个入度为 0 的事件，把它指向的事件入度减 1");
    SetTimer(g_hwnd, TIMER_ANIM, (UINT)g_interval, NULL);
    updateButtonState();
}

static int animStepOnce(void)
{
    int u, e, v;

    if (g_state != ST_ANIM) return 0;
    if (qFront >= qRear) {
        animRunning = 0;
        curVertex = -1;
        KillTimer(g_hwnd, TIMER_ANIM);

        if (seqCnt == nV) {
            wchar_t s[320];
            seqToStr(s, 300);
            swprintf(statusText, 512, L"拓扑排序完成：%d 个事件全部输出", seqCnt);
            swprintf(hintText, 512, L"拓扑序列：%s", s);
            if (autoCrit) {
                autoCrit = 0;
                if (computeCritical()) {
                    g_state = ST_CRIT;
                    swprintf(statusText, 512, L"完整演示：拓扑排序完成，关键路径已算出，最短总工期 %d", projectTime);
                    wcscpy(hintText, L"红色为关键活动；可在右侧点击某条关键路径单独高亮");
                }
            } else {
                g_state = ST_IDLE;
            }
        } else {
            markCycle();
            g_state = ST_IDLE;
            swprintf(statusText, 512, L"排序中断：只输出 %d / %d 个事件，存在环路", seqCnt, nV);
            wcscpy(hintText, L"黄色结点为环上或环后继结点，工程无法安排工期");
            autoCrit = 0;
        }
        updateButtonState();
        return 0;
    }

    u = qBuf[qFront++];
    seqBuf[seqCnt++] = u;
    curVertex = u;
    procFlag[u] = 1;

    for (e = head[u]; e != -1; e = eNext[e]) {
        v = eTo[e];
        if (--ind[v] == 0) qBuf[qRear++] = v;
    }

    swprintf(statusText, 512, L"第 %d 步：取出 %s，序列长度 %d，队列 %d",
             seqCnt, vName[u], seqCnt, qRear - qFront);
    {
        wchar_t s[320];
        seqToStr(s, 300);
        swprintf(hintText, 512, L"当前序列：%s", s);
    }
    return 1;
}

static void pauseResume(void)
{
    if (g_state != ST_ANIM) return;
    if (animRunning) {
        KillTimer(g_hwnd, TIMER_ANIM);
        animRunning = 0;
        wcscpy(statusText, L"动画已暂停，点「单步」继续走，或再点一次「暂停」恢复");
        wcscpy(hintText, L"暂停状态下可以用「单步」逐个讲解");
    } else {
        animRunning = 1;
        SetTimer(g_hwnd, TIMER_ANIM, (UINT)g_interval, NULL);
        wcscpy(statusText, L"动画继续播放");
    }
}

/* ====================================================== 文本 <-> 图 解析 */
static int parseGraph(const wchar_t *text, wchar_t *err, int errCap)
{
    int n = 0, m = 0, i, pos = 0, used = 0;
    int u, v, w;

    err[0] = 0;
    if (swscanf(text, L"%d %d%n", &n, &m, &used) != 2) {
        wcscpy(err, L"第一行应为：事件数 活动数");
        return 0;
    }
    if (n < 2 || n > MAXV) { swprintf(err, errCap, L"事件数需在 2~%d 之间", MAXV); return 0; }
    if (m < 1 || m > MAXE) { swprintf(err, errCap, L"活动数需在 1~%d 之间", MAXE); return 0; }

    graphInit(n);
    pos = used;
    for (i = 0; i < m; i++) {
        int got;
        while (text[pos] == L' ' || text[pos] == L'\t' || text[pos] == L'\r' || text[pos] == L'\n') pos++;
        if (!text[pos]) { swprintf(err, errCap, L"活动数据不足：应输入 %d 条，实际只有 %d 条", m, i); return 0; }
        got = swscanf(text + pos, L"%d %d %d%n", &u, &v, &w, &used);
        if (got != 3) { swprintf(err, errCap, L"第 %d 条活动格式错误，应为：起点 终点 工期", i + 1); return 0; }
        if (u < 1 || u > n || v < 1 || v > n) { swprintf(err, errCap, L"第 %d 条活动顶点编号越界（1~%d）", i + 1, n); return 0; }
        if (u == v) { swprintf(err, errCap, L"第 %d 条活动起点与终点相同（不允许自环）", i + 1); return 0; }
        if (w < 0) { swprintf(err, errCap, L"第 %d 条活动工期不能为负数", i + 1); return 0; }
        addEdge(u - 1, v - 1, w);
        pos += used;
    }
    if (nE == 0) { wcscpy(err, L"没有任何有效活动"); return 0; }
    return 1;
}

static void graphToText(wchar_t *buf, int cap)
{
    int e, len;
    swprintf(buf, cap, L"%d %d\r\n", nV, nE);
    len = (int)wcslen(buf);
    for (e = 0; e < nE; e++) {
        wchar_t line[64];
        swprintf(line, 64, L"%d %d %d\r\n", eFrom[e] + 1, eTo[e] + 1, eW[e]);
        if (len + (int)wcslen(line) >= cap - 2) break;
        wcscat(buf, line);
        len = (int)wcslen(buf);
    }
}

/* =============================================================== UI 动作 */
static void afterGraphChanged(void)
{
    layoutGraph();
    g_userView = 0;
    fitView();
    markCycle();
    selVertex = -1;
    selPath = -1;
    criticalValid = 0;
    pathCnt = 0;
    g_tblScroll = 0;
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void doSample(void)
{
    KillTimer(g_hwnd, TIMER_ANIM);
    g_state = ST_IDLE;
    animRunning = 0;
    autoCrit = 0;
    buildSample();
    afterGraphChanged();
    wcscpy(statusText, L"已载入内置样例工程：9 个事件、11 条活动（总工期 18）");
    wcscpy(hintText, L"点「拓扑演示」看动画，点「关键路径」标红关键活动");
    updateButtonState();
}

static void doCycleSample(void)
{
    KillTimer(g_hwnd, TIMER_ANIM);
    g_state = ST_IDLE;
    animRunning = 0;
    autoCrit = 0;
    buildCycleSample();
    afterGraphChanged();
    markCycle();
    wcscpy(statusText, L"已载入含环样例：V2→V3→V4→V2 构成回路，无法拓扑排序");
    wcscpy(hintText, L"黄色结点为环上或环后继结点；可点「拓扑演示」看算法如何发现它");
    updateButtonState();
}

/* ---------- 输入面板：文本校验与快捷编辑 ---------- */

/* 只校验不改图：成功返回 1，同时给出行数/活动数 */
static int validateText(const wchar_t *text, int *pn, int *pm, wchar_t *err, int cap)
{
    int n = 0, m = 0, i, pos, used = 0, u, v, w;

    *pn = 0;
    *pm = 0;
    err[0] = 0;

    if (swscanf(text, L"%d %d%n", &n, &m, &used) != 2) {
        wcscpy(err, L"第一行要写两个数：事件数 活动数");
        return 0;
    }
    if (n < 2 || n > MAXV) {
        swprintf(err, cap, L"事件数应在 2~%d 之间", MAXV);
        return 0;
    }
    if (m < 1 || m > MAXE) {
        swprintf(err, cap, L"活动数应在 1~%d 之间", MAXE);
        return 0;
    }
    *pn = n;
    *pm = m;

    pos = used;
    for (i = 0; i < m; i++) {
        int got;
        while (text[pos] == L' ' || text[pos] == L'\t' || text[pos] == L'\r' || text[pos] == L'\n') pos++;
        if (!text[pos]) {
            swprintf(err, cap, L"还差 %d 条活动（应为 %d 条）", m - i, m);
            return 0;
        }
        got = swscanf(text + pos, L"%d %d %d%n", &u, &v, &w, &used);
        if (got != 3) {
            swprintf(err, cap, L"第 %d 条活动格式不对，应为：起点 终点 工期", i + 1);
            return 0;
        }
        if (u < 1 || u > n || v < 1 || v > n) {
            swprintf(err, cap, L"第 %d 条活动的编号超出 1~%d", i + 1, n);
            return 0;
        }
        if (u == v) {
            swprintf(err, cap, L"第 %d 条活动起点和终点相同", i + 1);
            return 0;
        }
        if (w < 0) {
            swprintf(err, cap, L"第 %d 条活动工期为负数", i + 1);
            return 0;
        }
        pos += used;
    }
    return 1;
}

static void updateInputStatus(void)
{
    wchar_t *buf;
    int len, n = 0, m = 0, ok;
    wchar_t err[200];
    wchar_t msg[260];

    if (!g_inStatus || !g_edit) return;
    len = GetWindowTextLengthW(g_edit);
    buf = (wchar_t *)malloc((size_t)(len + 2) * sizeof(wchar_t));
    if (!buf) return;
    if (len > 0) GetWindowTextW(g_edit, buf, len + 1);
    else buf[0] = 0;

    ok = validateText(buf, &n, &m, err, 200);
    free(buf);

    if (ok) swprintf(msg, 260, L"格式正确：%d 个事件、%d 条活动", n, m);
    else swprintf(msg, 260, L"格式有误：%s", err);

    g_inStatusOK = ok;
    SetWindowTextW(g_inStatus, msg);
    InvalidateRect(g_inStatus, NULL, TRUE);
}

/* 追加一条活动：自动维护第一行的事件数/活动数 */
static void inputAddEdge(void)
{
    wchar_t un[16], vn[16], wn[16];
    wchar_t *buf, *rest, *out;
    int u, v, w, n = 0, m = 0, used = 0, len, cap, needNl;
    size_t restLen;

    GetWindowTextW(g_edU, un, 16);
    GetWindowTextW(g_edV, vn, 16);
    GetWindowTextW(g_edW, wn, 16);
    u = _wtoi(un);
    v = _wtoi(vn);
    w = _wtoi(wn);

    if (u <= 0 || v <= 0) {
        wcscpy(statusText, L"起点和终点都要填正整数编号");
        return;
    }
    if (u == v) {
        wcscpy(statusText, L"起点和终点不能是同一个事件");
        return;
    }
    if (w < 0) {
        wcscpy(statusText, L"工期不能为负");
        return;
    }

    len = GetWindowTextLengthW(g_edit);
    buf = (wchar_t *)malloc((size_t)(len + 2) * sizeof(wchar_t));
    if (!buf) return;
    if (len > 0) GetWindowTextW(g_edit, buf, len + 1);
    else buf[0] = 0;

    if (swscanf(buf, L"%d %d%n", &n, &m, &used) != 2) {
        n = 0; m = 0; used = 0;
        buf[0] = 0;
    }
    if (n < u) n = u;
    if (n < v) n = v;
    if (n < 2) n = 2;

    rest = buf + used;
    while (*rest == L'\r' || *rest == L'\n' || *rest == L' ') rest++;
    restLen = wcslen(rest);
    while (restLen > 0 && (rest[restLen - 1] == L'\r' || rest[restLen - 1] == L'\n' || rest[restLen - 1] == L' '))
        restLen--;
    needNl = (restLen > 0) ? 1 : 0;

    cap = (int)restLen + 128;
    out = (wchar_t *)malloc((size_t)cap * sizeof(wchar_t));
    if (out) {
        int p = swprintf(out, cap, L"%d %d\r\n", n, m + 1);
        wcsncpy(out + p, rest, (size_t)restLen);
        p += (int)restLen;
        if (needNl) { out[p++] = L'\r'; out[p++] = L'\n'; }
        out[p] = 0;
        swprintf(out + p, cap - p, L"%d %d %d\r\n", u, v, w);
        SetWindowTextW(g_edit, out);
        free(out);
    }
    free(buf);

    updateInputStatus();
    swprintf(statusText, 512, L"已添加 %d → %d（工期 %d），当前共 %d 条活动", u, v, w, m + 1);

    /* 连续录入更顺手：起点接上刚才的终点，终点预填下一个编号并全选 */
    {
        wchar_t tmp[16];
        swprintf(tmp, 16, L"%d", v);
        SetWindowTextW(g_edU, tmp);
        swprintf(tmp, 16, L"%d", v + 1);
        SetWindowTextW(g_edV, tmp);
        SetFocus(g_edV);
        SendMessageW(g_edV, EM_SETSEL, 0, -1);
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 删除最后一条活动 */
static void inputDeleteLast(void)
{
    wchar_t *buf, *out;
    int len, n = 0, m = 0, used = 0, i, lastStart = -1, cap;
    int hdrEnd;

    len = GetWindowTextLengthW(g_edit);
    if (len <= 0) return;
    buf = (wchar_t *)malloc((size_t)(len + 2) * sizeof(wchar_t));
    if (!buf) return;
    GetWindowTextW(g_edit, buf, len + 1);

    if (swscanf(buf, L"%d %d%n", &n, &m, &used) != 2) { free(buf); return; }
    hdrEnd = used;

    i = hdrEnd;
    while (buf[i]) {
        while (buf[i] == L'\r' || buf[i] == L'\n' || buf[i] == L' ') i++;
        if (!buf[i]) break;
        lastStart = i;
        while (buf[i] && buf[i] != L'\r' && buf[i] != L'\n') i++;
    }

    if (lastStart < 0) {
        wcscpy(statusText, L"已经没有可删除的活动了");
        free(buf);
        return;
    }
    buf[lastStart] = 0;

    cap = (int)wcslen(buf) + 32;
    out = (wchar_t *)malloc((size_t)cap * sizeof(wchar_t));
    if (out) {
        swprintf(out, cap, L"%d %d%s", n, (m > 0) ? m - 1 : 0, buf + hdrEnd);
        SetWindowTextW(g_edit, out);
        free(out);
        swprintf(statusText, 512, L"已删除最后一条活动，剩余 %d 条", (m > 0) ? m - 1 : 0);
    }
    free(buf);
    updateInputStatus();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void inputFillDemo(void)
{
    static const wchar_t sampleTxt[] =
        L"9 11\r\n"
        L"1 2 6\r\n1 3 4\r\n1 4 5\r\n2 5 1\r\n3 5 1\r\n4 6 2\r\n"
        L"5 7 9\r\n5 8 7\r\n6 8 4\r\n7 9 2\r\n8 9 4\r\n";
    SetWindowTextW(g_edit, sampleTxt);
    SetWindowTextW(g_edU, L"1");
    SetWindowTextW(g_edV, L"2");
    SetWindowTextW(g_edW, L"1");
    updateInputStatus();
    wcscpy(statusText, L"已填入示例数据，可直接改数字或继续添加活动");
}

static void inputClearAll(void)
{
    SetWindowTextW(g_edit, L"2 1\r\n1 2 1\r\n");
    SetWindowTextW(g_edU, L"1");
    SetWindowTextW(g_edV, L"2");
    SetWindowTextW(g_edW, L"1");
    updateInputStatus();
    wcscpy(statusText, L"已清空，从一条活动开始搭工程");
}

static void showInputPanel(void)
{
    wchar_t *buf;
    int i;

    g_inputMode = 1;
    showTable = 0;

    buf = (wchar_t *)malloc(20000 * sizeof(wchar_t));
    if (buf) {
        if (nV > 0) graphToText(buf, 20000);
        else wcscpy(buf, L"2 1\r\n1 2 1\r\n");
        SetWindowTextW(g_edit, buf);
        free(buf);
    }

    for (i = 0; i < 14; i++) if (g_inputCtrls[i]) ShowWindow(g_inputCtrls[i], SW_SHOW);
    SetWindowTextW(g_edU, L"1");
    SetWindowTextW(g_edV, L"2");
    SetWindowTextW(g_edW, L"1");
    updateInputStatus();
    SetFocus(g_edit);

    wcscpy(statusText, L"可以直接在右边填「起点 / 终点 / 工期」逐条添加，也可以整体粘贴或修改左侧文本");
    wcscpy(hintText, L"第一行是「事件数 活动数」，会在添加时自动更新；点「确定生成」即可画图");
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void hideInputPanel(void)
{
    int i;

    g_inputMode = 0;
    for (i = 0; i < 14; i++) if (g_inputCtrls[i]) ShowWindow(g_inputCtrls[i], SW_HIDE);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void confirmInput(void)
{
    wchar_t *buf;
    int len;
    wchar_t err[256];

    len = GetWindowTextLengthW(g_edit);
    if (len <= 0) {
        wcscpy(statusText, L"输入内容为空");
        wcscpy(hintText, L"请按格式填写：第一行「事件数 活动数」，之后每行「起点 终点 工期」");
        return;
    }
    buf = (wchar_t *)malloc((size_t)(len + 2) * sizeof(wchar_t));
    if (!buf) return;
    GetWindowTextW(g_edit, buf, len + 1);

    if (parseGraph(buf, err, 256)) {
        free(buf);
        hideInputPanel();
        afterGraphChanged();
        g_state = ST_IDLE;
        swprintf(statusText, 512, L"已根据输入生成网络：%d 个事件、%d 条活动", nV, nE);
        if (cycFlag[0]) {
            wcscpy(hintText, L"注意：该网络存在环路，无法进行拓扑排序（黄色结点）");
        } else {
            wcscpy(hintText, L"可以点「拓扑演示」或「关键路径」继续");
        }
        /* 判断是否有环 */
        {
            int c;
            if (!topoSort(topoOrder, &c)) {
                markCycle();
                wcscpy(statusText, L"已生成网络，但检测到环路，无法拓扑排序");
                wcscpy(hintText, L"黄色结点为环上或环后继结点");
            }
        }
    } else {
        free(buf);
        wcscpy(statusText, L"输入有误，请修正后重试");
        wcsncpy(hintText, err, 500);
        hintText[500] = 0;
    }
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* ---------------------------------------------------------- 文件读写 */
static int openTextFile(wchar_t *path, int cap, int save)
{
    OPENFILENAMEW ofn;
    path[0] = 0;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFile = path;
    ofn.nMaxFile = cap;
    ofn.lpstrFilter = L"工程文件 (*.txt)\0*.txt\0所有文件 (*.*)\0*.*\0";
    ofn.lpstrDefExt = L"txt";
    ofn.Flags = save ? (OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST)
                     : (OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST);
    return save ? GetSaveFileNameW(&ofn) : GetOpenFileNameW(&ofn);
}

static void loadFile(void)
{
    wchar_t path[MAX_PATH];
    FILE *fp;
    wchar_t *buf;
    long size;
    wchar_t err[256];

    if (!openTextFile(path, MAX_PATH, 0)) return;
    fp = _wfopen(path, L"rb");
    if (!fp) { wcscpy(statusText, L"文件打开失败"); return; }
    fseek(fp, 0, SEEK_END);
    size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (size <= 0 || size > 100000) { fclose(fp); wcscpy(statusText, L"文件为空或过大"); return; }
    buf = (wchar_t *)malloc((size_t)size + 4);
    if (!buf) { fclose(fp); return; }
    {
        char *raw = (char *)malloc((size_t)size + 4);
        int wlen;
        if (!raw) { free(buf); fclose(fp); return; }
        fread(raw, 1, (size_t)size, fp);
        raw[size] = 0;
        fclose(fp);
        wlen = MultiByteToWideChar(CP_UTF8, 0, raw, -1, buf, (int)(size + 1));
        if (wlen <= 0) MultiByteToWideChar(CP_ACP, 0, raw, -1, buf, (int)(size + 1));
        free(raw);
    }

    if (parseGraph(buf, err, 256)) {
        KillTimer(g_hwnd, TIMER_ANIM);
        g_state = ST_IDLE;
        autoCrit = 0;
        afterGraphChanged();
        swprintf(statusText, 512, L"已载入文件：%d 个事件、%d 条活动", nV, nE);
        if (!topoSort(topoOrder, &topoCnt)) {
            markCycle();
            wcscpy(statusText, L"文件已载入，但网络存在环路，无法拓扑排序");
            wcscpy(hintText, L"黄色结点为环上或环后继结点");
        } else {
            wcscpy(hintText, L"可以点「拓扑演示」或「关键路径」继续");
        }
    } else {
        wcscpy(statusText, L"文件内容格式有误");
        wcsncpy(hintText, err, 480);
    }
    free(buf);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

static void saveFile(void)
{
    wchar_t path[MAX_PATH];
    wchar_t *buf;
    FILE *fp;
    char *utf8;
    int need;

    if (!openTextFile(path, MAX_PATH, 1)) return;
    buf = (wchar_t *)malloc(20000 * sizeof(wchar_t));
    if (!buf) return;
    graphToText(buf, 20000);

    need = WideCharToMultiByte(CP_UTF8, 0, buf, -1, NULL, 0, NULL, NULL);
    utf8 = (char *)malloc((size_t)need + 1);
    if (!utf8) { free(buf); return; }
    WideCharToMultiByte(CP_UTF8, 0, buf, -1, utf8, need, NULL, NULL);

    fp = _wfopen(path, L"wb");
    if (fp) {
        fwrite(utf8, 1, (size_t)(need - 1), fp);
        fclose(fp);
        swprintf(statusText, 512, L"已保存工程文件：%d 个事件、%d 条活动", nV, nE);
    } else {
        wcscpy(statusText, L"保存失败，请检查路径权限");
    }
    free(utf8);
    free(buf);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* ------------------------------------------------------- 导出报告 / 图片 */
static void exportReport(void)
{
    wchar_t path[MAX_PATH];
    wchar_t *buf;
    int len = 0;
    int i, e;
    FILE *fp;
    char *utf8;
    int need;

    if (nV == 0) { wcscpy(statusText, L"没有工程数据可导出"); return; }
    if (!openTextFile(path, MAX_PATH, 1)) return;

    buf = (wchar_t *)malloc(60000 * sizeof(wchar_t));
    if (!buf) return;
    buf[0] = 0;

    len += swprintf(buf + len, 60000 - len, L"拓扑排序与关键路径分析报告\r\n");
    len += swprintf(buf + len, 60000 - len, L"=============================\r\n\r\n");
    len += swprintf(buf + len, 60000 - len, L"事件数：%d    活动数：%d\r\n\r\n", nV, nE);

    len += swprintf(buf + len, 60000 - len, L"一、活动清单\r\n");
    for (e = 0; e < nE; e++)
        len += swprintf(buf + len, 60000 - len, L"  a%-3d %s -> %s   工期 %d\r\n",
                        e + 1, vName[eFrom[e]], vName[eTo[e]], eW[e]);
    len += swprintf(buf + len, 60000 - len, L"\r\n");

    if (computeCritical()) {
        len += swprintf(buf + len, 60000 - len, L"二、拓扑序列\r\n  ");
        for (i = 0; i < topoCnt; i++)
            len += swprintf(buf + len, 60000 - len, L"%s%s", vName[topoOrder[i]],
                            (i < topoCnt - 1) ? L" -> " : L"\r\n");
        len += swprintf(buf + len, 60000 - len, L"\r\n");

        len += swprintf(buf + len, 60000 - len, L"三、事件时间参数\r\n");
        len += swprintf(buf + len, 60000 - len, L"  事件   最早ve   最迟vl   关键事件\r\n");
        for (i = 0; i < nV; i++)
            len += swprintf(buf + len, 60000 - len, L"  %-6s %-8d %-8d %s\r\n",
                            vName[i], ve[i], vl[i],
                            (ve[i] == vl[i]) ? L"是" : L"否");

        len += swprintf(buf + len, 60000 - len, L"\r\n四、活动时间参数\r\n");
        len += swprintf(buf + len, 60000 - len, L"  活动  起点  终点  工期  最早e  最迟l  余量  关键\r\n");
        for (e = 0; e < nE; e++)
            len += swprintf(buf + len, 60000 - len, L"  a%-4d %-5s %-5s %-5d %-6d %-6d %-5d %s\r\n",
                            e + 1, vName[eFrom[e]], vName[eTo[e]], eW[e],
                            actE[e], actL[e], actSlack[e], actCrit[e] ? L"是" : L"否");

        len += swprintf(buf + len, 60000 - len, L"\r\n五、关键路径（共 %d 条）\r\n", pathCnt);
        for (i = 0; i < pathCnt; i++) {
            int k;
            len += swprintf(buf + len, 60000 - len, L"  路径%d：", i + 1);
            for (k = 0; k < pathLen[i]; k++)
                len += swprintf(buf + len, 60000 - len, L"%s%s", vName[paths[i][k]],
                                (k < pathLen[i] - 1) ? L" -> " : L"");
            len += swprintf(buf + len, 60000 - len, L"    工期 %d\r\n", projectTime);
        }
        len += swprintf(buf + len, 60000 - len, L"\r\n工程最短总工期：%d\r\n", projectTime);
    } else {
        len += swprintf(buf + len, 60000 - len,
                        L"二、拓扑排序\r\n  该网络存在环路，无法完成拓扑排序，也不能计算关键路径。\r\n");
    }

    need = WideCharToMultiByte(CP_UTF8, 0, buf, -1, NULL, 0, NULL, NULL);
    utf8 = (char *)malloc((size_t)need + 3);
    if (utf8) {
        int n2 = WideCharToMultiByte(CP_UTF8, 0, buf, -1, utf8, need, NULL, NULL);
        fp = _wfopen(path, L"wb");
        if (fp) {
            fwrite("\xEF\xBB\xBF", 1, 3, fp);       /* UTF-8 BOM，方便记本事打开 */
            fwrite(utf8, 1, (size_t)(n2 - 1), fp);
            fclose(fp);
            swprintf(statusText, 512, L"分析报告已导出（含拓扑序列、ve/vl、关键路径）");
        } else {
            wcscpy(statusText, L"报告保存失败");
        }
        free(utf8);
    }
    free(buf);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* 保存画布为 BMP */
static void exportImage(void)
{
    wchar_t path[MAX_PATH];
    OPENFILENAMEW ofn;
    int w, h, i;
    HDC hdcScreen, hdcMem;
    HBITMAP bmp, old;
    BITMAPFILEHEADER fh;
    BITMAPINFOHEADER ih;
    unsigned char *bits = NULL;
    BITMAPINFO bi;
    FILE *fp;
    RECT saveCanvas;

    path[0] = 0;
    memset(&ofn, 0, sizeof ofn);
    ofn.lStructSize = sizeof ofn;
    ofn.hwndOwner = g_hwnd;
    ofn.lpstrFile = path;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrFilter = L"位图文件 (*.bmp)\0*.bmp\0";
    ofn.lpstrDefExt = L"bmp";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    if (!GetSaveFileNameW(&ofn)) return;

    w = g_rcCanvas.right - g_rcCanvas.left;
    h = g_rcCanvas.bottom - g_rcCanvas.top;
    if (w < 10 || h < 10) return;

    hdcScreen = GetDC(g_hwnd);
    hdcMem = CreateCompatibleDC(hdcScreen);

    memset(&bi, 0, sizeof bi);
    bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w;
    bi.bmiHeader.biHeight = -h;
    bi.bmiHeader.biPlanes = 1;
    bi.bmiHeader.biBitCount = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    bmp = CreateDIBSection(hdcMem, &bi, DIB_RGB_COLORS, (void **)&bits, NULL, 0);
    if (!bmp || !bits) { DeleteDC(hdcMem); ReleaseDC(g_hwnd, hdcScreen); return; }
    old = (HBITMAP)SelectObject(hdcMem, bmp);

    /* 把画布渲染到内存 DC 的 (0,0) 位置 */
    saveCanvas = g_rcCanvas;
    g_rcCanvas = (RECT){ 0, 0, w, h };
    fillRect(hdcMem, g_rcCanvas, RGB(255, 255, 255));
    drawCanvas(hdcMem);
    g_rcCanvas = saveCanvas;

    SelectObject(hdcMem, old);

    memset(&fh, 0, sizeof fh);
    fh.bfType = 0x4D42;
    fh.bfOffBits = sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER);
    fh.bfSize = fh.bfOffBits + (DWORD)w * h * 4;

    memset(&ih, 0, sizeof ih);
    ih.biSize = sizeof(BITMAPINFOHEADER);
    ih.biWidth = w;
    ih.biHeight = h;
    ih.biPlanes = 1;
    ih.biBitCount = 32;
    ih.biCompression = BI_RGB;
    ih.biSizeImage = (DWORD)w * h * 4;

    fp = _wfopen(path, L"wb");
    if (fp) {
        fwrite(&fh, sizeof fh, 1, fp);
        fwrite(&ih, sizeof ih, 1, fp);
        for (i = h - 1; i >= 0; i--)                 /* BMP 自下而上存储 */
            fwrite(bits + (size_t)i * w * 4, 1, (size_t)w * 4, fp);
        fclose(fp);
        swprintf(statusText, 512, L"画布已导出为图片（%d × %d）", w, h);
    } else {
        wcscpy(statusText, L"图片保存失败");
    }

    DeleteObject(bmp);
    DeleteDC(hdcMem);
    ReleaseDC(g_hwnd, hdcScreen);
    InvalidateRect(g_hwnd, NULL, FALSE);
}

/* -------------------------------------------------------------- 菜单 */
static HMENU buildMenu(void)
{
    HMENU main1 = CreateMenu();
    HMENU f = CreatePopupMenu();
    HMENU d = CreatePopupMenu();
    HMENU v = CreatePopupMenu();
    HMENU hp = CreatePopupMenu();

    AppendMenuW(f, MF_STRING, IDM_NEW, L"新建工程(输入数据)…");
    AppendMenuW(f, MF_STRING, IDM_SAMPLE, L"载入内置样例");
    AppendMenuW(f, MF_STRING, IDM_CYCLE, L"载入含环样例(教学)");
    AppendMenuW(f, MF_SEPARATOR, 0, NULL);
    AppendMenuW(f, MF_STRING, IDM_OPEN, L"打开工程文件…");
    AppendMenuW(f, MF_STRING, IDM_SAVE, L"保存工程文件…");
    AppendMenuW(f, MF_SEPARATOR, 0, NULL);
    AppendMenuW(f, MF_STRING, IDM_REPORT, L"导出分析报告…");
    AppendMenuW(f, MF_STRING, IDM_IMAGE, L"导出画布图片…");
    AppendMenuW(f, MF_SEPARATOR, 0, NULL);
    AppendMenuW(f, MF_STRING, IDM_EXIT, L"退出");

    AppendMenuW(d, MF_STRING, IDM_TOPO, L"拓扑排序动画");
    AppendMenuW(d, MF_STRING, IDM_PAUSE, L"暂停 / 继续");
    AppendMenuW(d, MF_STRING, IDM_STEP, L"单步执行");
    AppendMenuW(d, MF_SEPARATOR, 0, NULL);
    AppendMenuW(d, MF_STRING, IDM_CRIT, L"计算关键路径");
    AppendMenuW(d, MF_STRING, IDM_FULL, L"一键完整演示");
    AppendMenuW(d, MF_SEPARATOR, 0, NULL);
    AppendMenuW(d, MF_STRING, IDM_TABLE, L"活动参数表");

    AppendMenuW(v, MF_STRING, IDM_FIT, L"适配视图(复位缩放)");
    AppendMenuW(v, MF_STRING | (g_grid ? MF_CHECKED : MF_UNCHECKED), IDM_GRID, L"显示网格");

    AppendMenuW(hp, MF_STRING, IDM_HELP, L"操作说明");

    AppendMenuW(main1, MF_POPUP, (UINT_PTR)f, L"文件(&F)");
    AppendMenuW(main1, MF_POPUP, (UINT_PTR)d, L"演示(&D)");
    AppendMenuW(main1, MF_POPUP, (UINT_PTR)v, L"视图(&V)");
    AppendMenuW(main1, MF_POPUP, (UINT_PTR)hp, L"帮助(&H)");
    return main1;
}

static void showHelp(void)
{
    MessageBoxW(g_hwnd,
                L"1. 拓扑演示：自动逐条演示 Kahn 算法；「单步」可手动推进；滑块调节速度。\n"
                L"2. 关键路径：算出 ve/vl 并把关键活动标红；右侧列出全部关键路径，点击某条可单独高亮。\n"
                L"3. 画布：按住空白处拖动可平移，滚轮缩放，「适配视图」一键复位。\n"
                L"4. 鼠标悬停结点 / 活动边会显示参数气泡，点击结点在右下面板看详情。\n"
                L"5. 文件：可新建输入、打开/保存 txt 工程文件、导出分析报告与画布图片。\n"
                L"6. 若网络存在环路，环上及环后继结点会以黄色标出，无法拓扑排序。",
                L"操作说明", MB_OK | MB_ICONINFORMATION);
}

/* ============================================================ 命中测试 */
static void updateHover(int mx, int my)
{
    int i, e, bestNode = -1;
    double best = 1e9;
    int hoverEdgeNew = -1;

    hoverNode = -1;
    hoverEdge = -1;
    if (mx < g_rcCanvas.left || mx > g_rcCanvas.right ||
        my < g_rcCanvas.top || my > g_rcCanvas.bottom) return;

    for (i = 0; i < nV; i++) {
        double dx = invX(mx) - wx[i], dy = invY(my) - wy[i];
        double d = sqrt(dx * dx + dy * dy);
        if (d < R_WORLD + 6 && d < best) { best = d; bestNode = i; }
    }
    if (bestNode >= 0) { hoverNode = bestNode; return; }

    for (e = 0; e < nE; e++) {
        double d = distToSeg(mx, my,
                             sxOf(wx[eFrom[e]]), syOf(wy[eFrom[e]]),
                             sxOf(wx[eTo[e]]), syOf(wy[eTo[e]]));
        if (d < 7.0) { hoverEdgeNew = e; break; }
    }
    (void)best;
    hoverEdge = hoverEdgeNew;
}

/* ============================================================== 窗口过程 */
static void doCritical(void)
{
    KillTimer(g_hwnd, TIMER_ANIM);
    animRunning = 0;
    curVertex = -1;
    autoCrit = 0;

    if (computeCritical()) {
        g_state = ST_CRIT;
        selPath = -1;
        swprintf(statusText, 512, L"关键路径计算完成：最短总工期 %d，共 %d 条关键路径", projectTime, pathCnt);
        wcscpy(hintText, L"红色活动不可拖延；点击右侧某条路径可单独高亮");
    } else {
        g_state = ST_IDLE;
        markCycle();
        wcscpy(statusText, L"网络存在环路，无法计算关键路径");
        wcscpy(hintText, L"黄色结点为环上或环后继结点");
    }
    updateButtonState();
    InvalidateRect(g_hwnd, NULL, FALSE);
}

LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
{
    switch (msg) {
    case WM_CREATE:
        g_hwnd = hwnd;
        createFonts();
        createButtons(hwnd, ((CREATESTRUCTW *)lp)->hInstance);
        SetMenu(hwnd, buildMenu());
        buildSample();
        afterGraphChanged();
        animReset();
        wcscpy(statusText, L"已载入内置样例工程：9 个事件、11 条活动");
        wcscpy(hintText, L"拖拽画布可平移，滚轮缩放；悬停结点看参数");
        return 0;

    case WM_GETMINMAXINFO:
        ((MINMAXINFO *)lp)->ptMinTrackSize.x = 1120;
        ((MINMAXINFO *)lp)->ptMinTrackSize.y = 720;
        return 0;

    case WM_SIZE: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        moveControls(rc.right, rc.bottom);
        if (!g_userView) {
            g_rcCanvas = (RECT){ 16, 66, rc.right - 372, rc.bottom - 112 };
            fitView();
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;
    }

    case WM_PRINTCLIENT: {
        RECT rc;
        GetClientRect(hwnd, &rc);
        paintAll((HDC)wp, rc.right, rc.bottom);
        return 0;
    }

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hwnd, &ps);
        RECT rc;
        HDC mem;
        HBITMAP bmp, obmp;
        GetClientRect(hwnd, &rc);
        mem = CreateCompatibleDC(hdc);
        bmp = CreateCompatibleBitmap(hdc, rc.right, rc.bottom);
        obmp = (HBITMAP)SelectObject(mem, bmp);
        SetBkMode(mem, TRANSPARENT);
        paintAll(mem, rc.right, rc.bottom);
        BitBlt(hdc, 0, 0, rc.right, rc.bottom, mem, 0, 0, SRCCOPY);
        SelectObject(mem, obmp);
        DeleteObject(bmp);
        DeleteDC(mem);
        EndPaint(hwnd, &ps);
        return 0;
    }

    case WM_TIMER:
        if (wp == TIMER_ANIM) {
            animStepOnce();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_HSCROLL:
        if ((HWND)lp == g_slider) {
            int pos = (int)SendMessageW(g_slider, TBM_GETPOS, 0, 0);
            g_interval = pos * 100;
            if (g_interval < 200) g_interval = 200;
            if (g_state == ST_ANIM && animRunning) SetTimer(hwnd, TIMER_ANIM, (UINT)g_interval, NULL);
            swprintf(hintText, 512, L"动画间隔已设为 %d 毫秒（滑块越靠右越慢）", g_interval);
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_MOUSEWHEEL: {
        int delta = GET_WHEEL_DELTA_WPARAM(wp);
        POINT pt;
        pt.x = GET_X_LPARAM(lp);
        pt.y = GET_Y_LPARAM(lp);
        ScreenToClient(hwnd, &pt);

        if (pt.x > g_rcCanvas.left && pt.x < g_rcCanvas.right &&
            pt.y > g_rcCanvas.top && pt.y < g_rcCanvas.bottom) {
            double oldScale = g_scale;
            double wx0 = invX(pt.x), wy0 = invY(pt.y);
            if (delta > 0) g_scale *= 1.15; else g_scale /= 1.15;
            if (g_scale < 0.3) g_scale = 0.3;
            if (g_scale > 3.0) g_scale = 3.0;
            /* 以鼠标位置为锚点缩放 */
            g_offX = (pt.x - g_rcCanvas.left) - wx0 * g_scale;
            g_offY = (pt.y - g_rcCanvas.top) - wy0 * g_scale;
            g_userView = 1;
            (void)oldScale;
            InvalidateRect(hwnd, NULL, FALSE);
        } else {
            /* 右侧面板滚动事件表 */
            int old = g_tblScroll;
            if (delta < 0) g_tblScroll++;
            else if (g_tblScroll > 0) g_tblScroll--;
            if (g_tblScroll > nV - 1) g_tblScroll = nV > 0 ? nV - 1 : 0;
            if (g_tblScroll < 0) g_tblScroll = 0;
            if (old != g_tblScroll) InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_MOUSEMOVE: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);

        if (g_dragging) {
            int dx = mx - g_dragStartX, dy = my - g_dragStartY;
            if (abs(dx) > 3 || abs(dy) > 3) g_dragMoved = 1;
            g_offX = g_dragOffX + dx;
            g_offY = g_dragOffY + dy;
            g_userView = 1;
            InvalidateRect(hwnd, NULL, FALSE);
            return 0;
        }

        {
            int oldN = hoverNode, oldE = hoverEdge;
            g_mouseX = mx;
            g_mouseY = my;
            updateHover(mx, my);
            if (oldN != hoverNode || oldE != hoverEdge || hoverNode >= 0 || hoverEdge >= 0)
                InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONDOWN: {
        int mx = GET_X_LPARAM(lp), my = GET_Y_LPARAM(lp);
        int i, handled = 0;

        if (g_inputMode) return 0;
        if (showTable) { showTable = 0; InvalidateRect(hwnd, NULL, FALSE); return 0; }

        /* 1) 右侧路径行 */
        {
            RECT rc;
            GetClientRect(hwnd, &rc);
            if (mx > rc.right - 360) {
                for (i = 0; i < g_pathRowCnt; i++) {
                    if (my >= g_pathRowY[i] - 4 && my <= g_pathRowY[i] + 36) {
                        selPath = (selPath == g_pathRowIdx[i]) ? -1 : g_pathRowIdx[i];
                        if (selPath >= 0)
                            swprintf(statusText, 512, L"已选中路径 %d：画布只高亮这条关键路径", selPath + 1);
                        else
                            wcscpy(statusText, L"已取消路径选择，显示全部关键活动");
                        InvalidateRect(hwnd, NULL, FALSE);
                        return 0;
                    }
                }
                InvalidateRect(hwnd, NULL, FALSE);
                return 0;
            }
        }

        /* 2) 画布：点结点 / 开始拖拽 */
        if (mx >= g_rcCanvas.left && mx <= g_rcCanvas.right &&
            my >= g_rcCanvas.top && my <= g_rcCanvas.bottom) {
            int hit = -1;
            for (i = 0; i < nV; i++) {
                double dx = invX(mx) - wx[i], dy = invY(my) - wy[i];
                if (sqrt(dx * dx + dy * dy) < R_WORLD + 6) { hit = i; break; }
            }
            if (hit >= 0) {
                selVertex = (selVertex == hit) ? -1 : hit;
                if (selVertex >= 0)
                    swprintf(statusText, 512, L"选中事件 %s：入度 %d", vName[hit], indeg0[hit]);
                handled = 1;
            }
            g_dragging = 1;
            g_dragMoved = 0;
            g_dragStartX = mx;
            g_dragStartY = my;
            g_dragOffX = g_offX;
            g_dragOffY = g_offY;
            SetCapture(hwnd);
            if (handled) InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;
    }

    case WM_LBUTTONUP:
        if (g_dragging) {
            g_dragging = 0;
            ReleaseCapture();
            if (g_dragMoved) {
                swprintf(statusText, 512, L"画布已平移，可用「适配视图」复位");
                InvalidateRect(hwnd, NULL, FALSE);
            }
        }
        return 0;

    case WM_KEYDOWN:
        if (wp == VK_ESCAPE) {
            if (showTable) { showTable = 0; InvalidateRect(hwnd, NULL, FALSE); }
            else if (g_inputMode) hideInputPanel();
        }
        if (wp == VK_SPACE) {
            if (g_state == ST_ANIM) { KillTimer(hwnd, TIMER_ANIM); animRunning = 0; }
            animStepOnce();
            InvalidateRect(hwnd, NULL, FALSE);
        }
        return 0;

    case WM_CTLCOLORSTATIC:
        if ((HWND)lp == g_inStatus) {
            static HBRUSH brBg = NULL;
            if (!brBg) brBg = CreateSolidBrush(RGB(250, 251, 253));
            SetBkMode((HDC)wp, TRANSPARENT);
            SetTextColor((HDC)wp, (g_inStatusOK == 1) ? C_OK : C_CRIT);
            return (LRESULT)brBg;
        }
        if ((HWND)lp == g_lblU || (HWND)lp == g_lblV || (HWND)lp == g_lblW) {
            static HBRUSH brCard = NULL;
            if (!brCard) brCard = CreateSolidBrush(RGB(246, 249, 254));
            SetBkMode((HDC)wp, TRANSPARENT);
            SetBkColor((HDC)wp, RGB(246, 249, 254));
            SetTextColor((HDC)wp, C_SUB);
            return (LRESULT)brCard;
        }
        break;

    case WM_COMMAND:
        switch (LOWORD(wp)) {
        case IDC_SAMPLE: case IDM_SAMPLE:  doSample(); break;
        case IDM_CYCLE:   doCycleSample(); break;
        case IDC_TOPO:   case IDM_TOPO:    if (!g_inputMode) animStart(); break;
        case IDC_STEP:   case IDM_STEP:
            if (g_state != ST_ANIM) {
                animStart();
                if (g_state == ST_ANIM) { KillTimer(hwnd, TIMER_ANIM); animRunning = 0; }
            }
            animStepOnce();
            break;
        case IDC_CRIT:   case IDM_CRIT:    doCritical(); break;
        case IDC_TABLE:  case IDM_TABLE:   showTable = !showTable; break;
        case IDC_FIT:    case IDM_FIT:     g_userView = 0; fitView(); wcscpy(statusText, L"视图已复位"); break;
        case IDM_FULL:
            autoCrit = 1;
            animStart();
            wcscpy(statusText, L"完整演示：先做拓扑排序，完成后自动计算关键路径");
            break;
        case IDM_PAUSE:   pauseResume(); break;
        case IDM_NEW:     if (!g_inputMode) showInputPanel(); break;
        case IDM_OPEN:    loadFile(); break;
        case IDM_SAVE:    saveFile(); break;
        case IDM_REPORT:  exportReport(); break;
        case IDM_IMAGE:   exportImage(); break;
        case IDM_GRID:
            g_grid = !g_grid;
            CheckMenuItem(GetMenu(hwnd), IDM_GRID, MF_BYCOMMAND | (g_grid ? MF_CHECKED : MF_UNCHECKED));
            break;
        case IDM_HELP:    showHelp(); break;
        case IDM_EXIT:    DestroyWindow(hwnd); return 0;
        case IDC_INPUT_OK:     confirmInput(); break;
        case IDC_INPUT_CANCEL: hideInputPanel(); wcscpy(statusText, L"已取消输入"); break;
        case IDC_IN_ADD:       inputAddEdge(); break;
        case IDC_IN_DEL:       inputDeleteLast(); break;
        case IDC_IN_DEMO:      inputFillDemo(); break;
        case IDC_IN_CLEAR:     inputClearAll(); break;
        case IDC_IN_TEXT:
            if (HIWORD(wp) == EN_CHANGE && g_inputMode) updateInputStatus();
            break;
        }
        InvalidateRect(hwnd, NULL, FALSE);
        return 0;

    case WM_DESTROY:
        KillTimer(hwnd, TIMER_ANIM);
        if (g_font) DeleteObject(g_font);
        if (g_fontBold) DeleteObject(g_fontBold);
        if (g_fontTitle) DeleteObject(g_fontTitle);
        if (g_fontSmall) DeleteObject(g_fontSmall);
        PostQuitMessage(0);
        return 0;
    }
    return DefWindowProcW(hwnd, msg, wp, lp);
}

int WINAPI WinMain(HINSTANCE hInst, HINSTANCE hPrev, LPSTR cmd, int show)
{
    WNDCLASSEXW wc;
    HWND hwnd;
    MSG msg;
    INITCOMMONCONTROLSEX icc;

    (void)hPrev; (void)cmd;

    icc.dwSize = sizeof icc;
    icc.dwICC = ICC_BAR_CLASSES;
    InitCommonControlsEx(&icc);

    memset(&wc, 0, sizeof wc);
    wc.cbSize = sizeof wc;
    wc.style = CS_HREDRAW | CS_VREDRAW;
    wc.lpfnWndProc = WndProc;
    wc.hInstance = hInst;
    wc.hCursor = LoadCursor(NULL, IDC_ARROW);
    wc.hbrBackground = NULL;
    wc.lpszClassName = L"TopoCriticalPathWnd";
    RegisterClassExW(&wc);

    hwnd = CreateWindowExW(0, L"TopoCriticalPathWnd",
                           L"拓扑排序与关键路径可视化演示系统 v2",
                           WS_OVERLAPPEDWINDOW,
                           CW_USEDEFAULT, CW_USEDEFAULT, 1360, 860,
                           NULL, NULL, hInst, NULL);
    if (!hwnd) return 0;

    ShowWindow(hwnd, show);
    UpdateWindow(hwnd);

    while (GetMessageW(&msg, NULL, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return 0;
}