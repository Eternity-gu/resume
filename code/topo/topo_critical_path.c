/* ============================================================================
   拓扑排序与关键路径（AOV / AOE 网）可视化演示系统
   ----------------------------------------------------------------------------
   语言   ：纯 C（C89/C99 兼容，Windows / Linux 均可编译）
   数据结构：有向图（邻接表存储）、队列（数组实现）
   算法   ：Kahn 拓扑排序、正向递推求 ve[]、反向递推求 vl[]、
            活动时间余量判定关键活动、DFS 枚举全部关键路径
   可视化 ：控制台彩色字符界面 + 分步动画（每步暂停刷新入度与队列）
   编译   ：gcc topo_critical_path.c -o topo
            （Windows 下 Dev-C++ / CodeBlocks 直接编译运行即可）
   ============================================================================ */

#define _CRT_SECURE_NO_WARNINGS

#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L   /* 使 Linux/GCC 下 nanosleep 可用 */
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <windows.h>
#endif

#define MAXV    60      /* 最大事件（顶点）数 */
#define MAXE    400     /* 最大活动（边）数   */
#define NAMELEN 16      /* 事件名称长度       */

/* ============================ 一、全局数据结构 ============================ */

static int  nV = 0;                 /* 事件（顶点）个数 */
static int  nE = 0;                 /* 活动（边）条数   */
static char vName[MAXV][NAMELEN];   /* 事件名称         */

static int  head[MAXV];             /* 邻接表头指针     */
static int  eFrom[MAXE];            /* 边的起点         */
static int  eTo[MAXE];              /* 边的终点         */
static int  eW[MAXE];               /* 边的权值（工期） */
static int  eNext[MAXE];            /* 邻接表下一指针   */
static int  indeg0[MAXV];           /* 原始入度         */

/* 计算结果 */
static int  topoOrder[MAXV];        /* 拓扑序列         */
static int  topoCnt = 0;
static int  ve[MAXV];               /* 事件最早发生时间 */
static int  vl[MAXV];               /* 事件最迟发生时间 */
static int  actE[MAXE];             /* 活动最早开始时间 */
static int  actL[MAXE];             /* 活动最迟开始时间 */
static int  actSlack[MAXE];         /* 活动时间余量     */
static int  actCrit[MAXE];          /* 是否关键活动     */
static int  projectTime = 0;        /* 工程最短总工期   */
static int  criticalValid = 0;      /* 关键路径是否已算出 */

/* ============================== 二、彩色输出 ============================== */

enum { CLR_DEF = 0, CLR_TITLE, CLR_HL, CLR_CRIT, CLR_OK, CLR_DIM };

static void clr(int c)
{
#ifdef _WIN32
    WORD attr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE;
    switch (c) {
    case CLR_TITLE: attr = FOREGROUND_GREEN | FOREGROUND_BLUE | FOREGROUND_INTENSITY; break;
    case CLR_HL:    attr = FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY; break;
    case CLR_CRIT:  attr = FOREGROUND_RED | FOREGROUND_INTENSITY; break;
    case CLR_OK:    attr = FOREGROUND_GREEN | FOREGROUND_INTENSITY; break;
    case CLR_DIM:   attr = FOREGROUND_INTENSITY; break;
    default:        break;
    }
    SetConsoleTextAttribute(GetStdHandle(STD_OUTPUT_HANDLE), attr);
#else
    switch (c) {
    case CLR_TITLE: fputs("\033[36m", stdout);  break;
    case CLR_HL:    fputs("\033[1;33m", stdout); break;
    case CLR_CRIT:  fputs("\033[1;31m", stdout); break;
    case CLR_OK:    fputs("\033[1;32m", stdout); break;
    case CLR_DIM:   fputs("\033[90m", stdout);  break;
    default:        fputs("\033[0m", stdout);   break;
    }
#endif
    fflush(stdout);
}

#define RESET() clr(CLR_DEF)

static void mySleep(int ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    struct timespec ts;
    ts.tv_sec  = ms / 1000;
    ts.tv_nsec = (long)(ms % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

/* 等待回车（单步演示用） */
static void waitEnter(void)
{
    char buf[64];
    clr(CLR_DIM);
    printf("      ... 按回车继续 ");
    RESET();
    fflush(stdout);
    if (!fgets(buf, sizeof buf, stdin)) { /* EOF 直接放行 */ }
}

/* 安全读取一行整数，成功返回 1 */
static int askInt(const char *prompt, int *out)
{
    char buf[128];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof buf, stdin)) return 0;
    return sscanf(buf, "%d", out) == 1;
}

/* 安全读取一条边：起点 终点 工期 */
static int askEdge(const char *prompt, int *u, int *v, int *w)
{
    char buf[128];
    printf("%s", prompt);
    fflush(stdout);
    if (!fgets(buf, sizeof buf, stdin)) return 0;
    return sscanf(buf, "%d %d %d", u, v, w) == 3;
}

/* ============================ 三、图的建立操作 ============================ */

static void graphInit(int n)
{
    int i;
    nV = n;
    nE = 0;
    topoCnt = 0;
    criticalValid = 0;
    projectTime = 0;
    for (i = 0; i < nV && i < MAXV; i++) {
        head[i]   = -1;
        indeg0[i] = 0;
        sprintf(vName[i], "V%d", i + 1);
    }
}

/* 插入一条活动：u -> v，工期 w */
static void addEdge(int u, int v, int w)
{
    if (nE >= MAXE) return;
    eFrom[nE] = u;
    eTo[nE]   = v;
    eW[nE]    = w;
    eNext[nE] = head[u];
    head[u]   = nE;
    indeg0[v]++;
    nE++;
}

/* 内置样例工程（经典 AOE 网，关键路径 V1->V2->V5->V7->V9，总工期 18） */
static void buildSample(void)
{
    graphInit(9);
    addEdge(0, 1, 6);   /* a1  V1->V2  6  */
    addEdge(0, 2, 4);   /* a2  V1->V3  4  */
    addEdge(0, 3, 5);   /* a3  V1->V4  5  */
    addEdge(1, 4, 1);   /* a4  V2->V5  1  */
    addEdge(2, 4, 1);   /* a5  V3->V5  1  */
    addEdge(3, 5, 2);   /* a6  V4->V6  2  */
    addEdge(4, 6, 9);   /* a7  V5->V7  9  */
    addEdge(4, 7, 7);   /* a8  V5->V8  7  */
    addEdge(5, 7, 4);   /* a9  V6->V8  4  */
    addEdge(6, 8, 2);   /* a10 V7->V9  2  */
    addEdge(7, 8, 4);   /* a11 V8->V9  4  */
}

/* 手动录入工程网络 */
static void inputGraph(void)
{
    int n = 0, m = 0, i, u, v, w, ok = 1;

    if (!askInt("  请输入事件（顶点）个数 (2~60): ", &n)) { printf("  输入非法。\n"); return; }
    if (n < 2 || n > MAXV) { printf("  顶点个数超出范围。\n"); return; }

    graphInit(n);

    if (!askInt("  请输入活动（边）条数 (1~400): ", &m)) { printf("  输入非法。\n"); return; }
    if (m < 1 || m > MAXE) { printf("  活动条数超出范围。\n"); return; }

    printf("  依次输入每条活动：起点 终点 持续时间（顶点编号 1~%d）\n", n);
    for (i = 0; i < m; i++) {
        char tip[64];
        sprintf(tip, "    第%d条: ", i + 1);
        if (!askEdge(tip, &u, &v, &w)) {
            printf("    该行格式错误，已跳过。\n");
            continue;
        }
        if (u < 1 || u > n || v < 1 || v > n) { printf("    顶点编号越界，已跳过。\n"); ok = 0; continue; }
        if (u == v)  { printf("    不允许自环，已跳过。\n"); ok = 0; continue; }
        if (w < 0)   { printf("    工期不能为负，已跳过。\n"); ok = 0; continue; }
        addEdge(u - 1, v - 1, w);
    }
    (void)ok;
    printf("\n  录入完成：%d 个事件，%d 条活动。\n", nV, nE);
}

/* ============================ 四、拓扑排序算法 ============================ */

/* 返回 1 表示拓扑成功（无环），0 表示存在环 */
static int topoSort(int order[], int *cnt)
{
    int ind[MAXV], q[MAXV];
    int front = 0, rear = 0;
    int i, e, u, v, c = 0;

    for (i = 0; i < nV; i++) ind[i] = indeg0[i];
    for (i = 0; i < nV; i++) if (ind[i] == 0) q[rear++] = i;

    while (front < rear) {
        u = q[front++];
        order[c++] = u;
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (--ind[v] == 0) q[rear++] = v;
        }
    }
    *cnt = c;
    return (c == nV);
}

/* 打印一行入度信息：入度为 0 绿色，当前处理顶点黄色 */
static void printIndegreeLine(const int ind[], int cur)
{
    int i;
    printf("     入度表: ");
    for (i = 0; i < nV; i++) {
        if (i == cur)          clr(CLR_HL);
        else if (ind[i] == 0)  clr(CLR_OK);
        else                   clr(CLR_DEF);
        printf("%s:%d  ", vName[i], ind[i]);
    }
    RESET();
    printf("\n");
}

/* 分步动画演示拓扑排序，autoRun = 1 自动播放，0 单步按回车 */
static int topoDemo(int autoRun)
{
    int ind[MAXV], q[MAXV], seq[MAXV];
    int front = 0, rear = 0;
    int i, e, u, v, c = 0, step = 0;
    int ok;

    for (i = 0; i < nV; i++) ind[i] = indeg0[i];
    for (i = 0; i < nV; i++) if (ind[i] == 0) q[rear++] = i;

    clr(CLR_TITLE);
    printf("\n  ================= 拓扑排序（Kahn 算法）分步演示 =================\n");
    RESET();
    printf("  初始入度为 0 的事件入队: ");
    if (front == rear) printf("(无，说明存在从入度非 0 开始的环路)");
    for (i = front; i < rear; i++) { clr(CLR_OK); printf("%s  ", vName[q[i]]); }
    RESET();
    printf("\n");
    printIndegreeLine(ind, -1);
    if (!autoRun) waitEnter();
    else mySleep(400);

    while (front < rear) {
        u = q[front++];
        seq[c++] = u;
        step++;

        printf("\n");
        clr(CLR_HL);
        printf("  [第 %2d 步] 出队事件 %s，加入拓扑序列\n", step, vName[u]);
        RESET();

        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            printf("           活动 %s->%s 完成，%s 的入度 %d -> %d",
                   vName[u], vName[v], vName[v], ind[v], ind[v] - 1);
            ind[v]--;
            if (ind[v] == 0) {
                q[rear++] = v;
                clr(CLR_OK);
                printf("  ★入度为 0，入队");
                RESET();
            }
            printf("\n");
        }

        clr(CLR_OK);
        printf("           当前拓扑序列: ");
        for (i = 0; i < c; i++) printf("%s%s", vName[seq[i]], (i < c - 1) ? " -> " : "");
        RESET();
        printf("\n");
        printIndegreeLine(ind, -1);

        printf("           等待队列: ");
        if (front == rear) printf("(空)");
        for (i = front; i < rear; i++) { clr(CLR_TITLE); printf("%s ", vName[q[i]]); }
        RESET();
        printf("\n");

        if (!autoRun && front < rear) waitEnter();
        else mySleep(350);
    }

    printf("\n");
    ok = (c == nV);
    if (ok) {
        clr(CLR_OK);
        printf("  √ 拓扑排序成功，拓扑序列为: ");
        for (i = 0; i < c; i++) printf("%s%s", vName[seq[i]], (i < c - 1) ? " -> " : "");
        printf("\n");
        RESET();
    } else {
        clr(CLR_CRIT);
        printf("  × 只输出了 %d / %d 个事件，工程网络中存在环（循环依赖），无法安排工期！\n", c, nV);
        printf("    请检查活动之间的先后关系是否构成回路。\n");
        RESET();
    }

    /* 保存结果供后续使用 */
    topoCnt = c;
    for (i = 0; i < c; i++) topoOrder[i] = seq[i];
    return ok;
}

/* ============================ 五、关键路径计算 ============================ */

/* 计算 ve / vl / e / l / 时间余量 / 关键活动，成功返回 1 */
static int computeCritical(void)
{
    int i, e, u, v;

    if (nV == 0) return 0;
    if (!topoSort(topoOrder, &topoCnt)) {
        criticalValid = 0;
        clr(CLR_CRIT);
        printf("\n  × 存在环，无法计算关键路径。\n");
        RESET();
        return 0;
    }

    /* 1. 正向递推：事件最早发生时间 ve */
    for (i = 0; i < nV; i++) ve[i] = 0;
    for (i = 0; i < topoCnt; i++) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (ve[u] + eW[e] > ve[v]) ve[v] = ve[u] + eW[e];
        }
    }

    /* 2. 工程总工期 = 汇点 ve 的最大值 */
    projectTime = 0;
    for (i = 0; i < nV; i++) if (ve[i] > projectTime) projectTime = ve[i];

    /* 3. 反向递推：事件最迟发生时间 vl */
    for (i = 0; i < nV; i++) vl[i] = projectTime;
    for (i = topoCnt - 1; i >= 0; i--) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            v = eTo[e];
            if (vl[v] - eW[e] < vl[u]) vl[u] = vl[v] - eW[e];
        }
    }

    /* 4. 活动的 e / l / 时间余量 / 是否关键活动 */
    for (e = 0; e < nE; e++) {
        actE[e]     = ve[eFrom[e]];
        actL[e]     = vl[eTo[e]] - eW[e];
        actSlack[e] = actL[e] - actE[e];
        actCrit[e]  = (actSlack[e] == 0);
    }

    criticalValid = 1;
    return 1;
}

/* 事件参数表 */
static void showEventTable(void)
{
    int i;
    clr(CLR_TITLE);
    printf("\n  ------------------ 事件（顶点）时间参数表 ------------------\n");
    RESET();
    printf("    %-6s %-10s %-10s %-12s\n", "事件", "最早ve", "最迟vl", "是否关键事件");
    for (i = 0; i < nV; i++) {
        int crit = (ve[i] == vl[i]);
        if (crit) clr(CLR_CRIT);
        printf("    %-6s %-10d %-10d %-12s\n",
               vName[i], ve[i], vl[i], crit ? "是" : "否");
        RESET();
    }
}

/* 活动参数表 */
static void showActivityTable(void)
{
    int e;
    clr(CLR_TITLE);
    printf("\n  ------------------- 活动（边）时间参数表 -------------------\n");
    RESET();
    printf("    %-6s %-8s %-8s %-8s %-10s %-10s %-10s %s\n",
           "活动", "起点", "终点", "工期", "最早e", "最迟l", "余量", "关键?");
    for (e = 0; e < nE; e++) {
        if (actCrit[e]) clr(CLR_CRIT);
        printf("    %-6d %-8s %-8s %-8d %-10d %-10d %-10d %s\n",
               e + 1, vName[eFrom[e]], vName[eTo[e]], eW[e],
               actE[e], actL[e], actSlack[e], actCrit[e] ? "是 ★" : "否");
        RESET();
    }
}

/* ---- DFS 枚举全部关键路径 ---- */
static int  pathBuf[MAXV];
static int  pathLen = 0;
static int  pathCnt = 0;
static int  pathOverflow = 0;
#define MAXPATH 20

static void dfsCritical(int u)
{
    int e, hasNext = 0;

    pathBuf[pathLen++] = u;

    for (e = head[u]; e != -1; e = eNext[e]) {
        if (actCrit[e]) { hasNext = 1; break; }
    }

    /* 没有后续关键活动 —— 到达工程终点，输出一条关键路径 */
    if (!hasNext) {
        if (pathCnt < MAXPATH) {
            int i;
            pathCnt++;
            clr(CLR_CRIT);
            printf("    关键路径 %d: ", pathCnt);
            for (i = 0; i < pathLen; i++)
                printf("%s%s", vName[pathBuf[i]], (i < pathLen - 1) ? " -> " : "");
            printf("    工期 = %d\n", projectTime);
            RESET();
        } else {
            pathOverflow = 1;
        }
    }

    for (e = head[u]; e != -1; e = eNext[e]) {
        if (actCrit[e] && pathLen < MAXV - 1) dfsCritical(eTo[e]);
    }

    pathLen--;
}

static void showCriticalPaths(void)
{
    int i, started = 0;

    clr(CLR_TITLE);
    printf("\n  ==================== 关键路径分析 ====================\n");
    RESET();

    pathLen = 0;
    pathCnt = 0;
    pathOverflow = 0;

    for (i = 0; i < nV; i++) {
        /* 从源事件出发，且该源事件本身处在关键路径上 */
        if (indeg0[i] == 0 && ve[i] == 0 && vl[i] == 0) {
            started = 1;
            dfsCritical(i);
        }
    }

    if (!started) {
        printf("    未找到起点事件。\n");
        return;
    }
    if (pathCnt == 0) {
        printf("    未找到关键路径（网络可能不连通）。\n");
    }
    if (pathOverflow) {
        printf("    （关键路径过多，仅显示前 %d 条）\n", MAXPATH);
    }

    clr(CLR_OK);
    printf("\n    √ 工程最短总工期 = %d（关键路径长度）\n", projectTime);
    printf("    √ 关键路径上的活动不能拖延，否则整个工程延期。\n");
    RESET();
}

/* ============================== 六、网络图显示 ============================== */

static void showGraph(void)
{
    int i, e, u, l, maxLayer = 0;
    int layer[MAXV];
    int ok;

    if (nV == 0) { printf("\n  当前没有工程网络，请先新建或载入样例。\n"); return; }

    clr(CLR_TITLE);
    printf("\n  ==================== 工程网络（AOE 网）结构 ====================\n");
    RESET();
    printf("  事件数: %d    活动数: %d", nV, nE);
    if (criticalValid) printf("    工程工期: %d", projectTime);
    printf("\n\n");

    /* 1. 邻接表 */
    clr(CLR_TITLE);
    printf("  [1] 邻接表（弧后括号内为该活动的工期）\n");
    RESET();
    for (i = 0; i < nV; i++) {
        printf("      ");
        clr(CLR_OK);
        printf("%-4s", vName[i]);
        RESET();
        printf("(入度%d) ->", indeg0[i]);

        if (head[i] == -1) printf("  /");
        for (e = head[i]; e != -1; e = eNext[e]) {
            if (criticalValid && actCrit[e]) clr(CLR_CRIT);
            printf("  %s[%d]", vName[eTo[e]], eW[e]);
            RESET();
        }
        printf("\n");
    }

    /* 2. 分层视图 */
    ok = topoSort(topoOrder, &topoCnt);
    if (!ok) {
        clr(CLR_CRIT);
        printf("\n  × 网络存在环，无法分层。\n");
        RESET();
        return;
    }

    for (i = 0; i < nV; i++) layer[i] = 0;
    for (i = 0; i < topoCnt; i++) {
        u = topoOrder[i];
        for (e = head[u]; e != -1; e = eNext[e]) {
            if (layer[u] + 1 > layer[eTo[e]]) layer[eTo[e]] = layer[u] + 1;
        }
    }
    for (i = 0; i < nV; i++) if (layer[i] > maxLayer) maxLayer = layer[i];

    clr(CLR_TITLE);
    printf("\n  [2] 分层视图（同一层的事件可以并行开展）\n");
    RESET();
    for (l = 0; l <= maxLayer; l++) {
        printf("      第 %d 层: ", l);
        for (i = 0; i < nV; i++) {
            if (layer[i] != l) continue;
            if (criticalValid && ve[i] == vl[i]) clr(CLR_CRIT);
            else clr(CLR_OK);
            printf("[%s] ", vName[i]);
            RESET();
        }
        printf("\n");
    }

    /* 3. 弧列表 */
    clr(CLR_TITLE);
    printf("\n  [3] 活动列表（红色为关键活动）\n");
    RESET();
    for (e = 0; e < nE; e++) {
        if (criticalValid && actCrit[e]) clr(CLR_CRIT);
        printf("      a%-3d %s --%d--> %s\n", e + 1, vName[eFrom[e]], eW[e], vName[eTo[e]]);
        RESET();
    }

    if (!criticalValid) {
        clr(CLR_DIM);
        printf("\n  提示：执行「关键路径计算」后，关键活动与关键事件会以红色标出。\n");
        RESET();
    }
}

/* ============================== 七、修改工期 ============================== */

static void modifyWeight(void)
{
    int idx, w;

    if (nE == 0) { printf("\n  当前没有活动。\n"); return; }

    printf("\n  现有活动：\n");
    for (idx = 0; idx < nE; idx++)
        printf("    a%-3d %s --%d--> %s\n", idx + 1, vName[eFrom[idx]], eW[idx], vName[eTo[idx]]);

    if (!askInt("\n  请输入要修改的活动编号: ", &idx)) { printf("  输入非法。\n"); return; }
    if (idx < 1 || idx > nE) { printf("  编号越界。\n"); return; }

    if (!askInt("  请输入新的工期: ", &w)) { printf("  输入非法。\n"); return; }
    if (w < 0) { printf("  工期不能为负。\n"); return; }

    eW[idx - 1] = w;
    criticalValid = 0;
    clr(CLR_OK);
    printf("  已修改：a%d  %s --%d--> %s\n",
           idx, vName[eFrom[idx - 1]], w, vName[eTo[idx - 1]]);
    RESET();
    printf("  下一次计算将按新工期重新求解关键路径。\n");
}

/* ============================== 八、菜单与主程序 ============================== */

static void printBanner(void)
{
    clr(CLR_TITLE);
    printf("\n  ############################################################\n");
    printf("  #                                                          #\n");
    printf("  #        拓扑排序与关键路径（AOV / AOE 网）演示系统        #\n");
    printf("  #              数据结构课程设计  纯 C 实现                 #\n");
    printf("  #                                                          #\n");
    printf("  ############################################################\n");
    RESET();
    printf("  当前工程: %d 个事件, %d 条活动", nV, nE);
    if (criticalValid) printf(", 总工期 %d", projectTime);
    printf("\n");
}

static void printMenu(void)
{
    printf("\n");
    clr(CLR_TITLE);
    printf("  ------------------------- 功能菜单 -------------------------\n");
    RESET();
    printf("    1. 新建工程网络（手动输入事件与活动）\n");
    printf("    2. 载入内置样例工程（经典 AOE 网）\n");
    printf("    3. 查看网络结构（邻接表 / 分层视图 / 活动列表）\n");
    printf("    4. 拓扑排序演示（分步动画）\n");
    printf("    5. 关键路径计算与展示（ve / vl / 关键路径）\n");
    printf("    6. 一键完整演示（拓扑排序 + 关键路径）\n");
    printf("    7. 修改某活动工期\n");
    printf("    0. 退出系统\n");
    clr(CLR_TITLE);
    printf("  ------------------------------------------------------------\n");
    RESET();
}

/* 完整演示 */
static void fullDemo(void)
{
    int ok;

    ok = topoDemo(0);           /* 单步演示 */
    if (!ok) {
        clr(CLR_CRIT);
        printf("\n  拓扑排序失败，无法继续计算关键路径。\n");
        RESET();
        return;
    }

    if (!computeCritical()) return;

    showEventTable();
    showActivityTable();
    showCriticalPaths();

    clr(CLR_TITLE);
    printf("\n  ======================= 可视化说明 =======================\n");
    RESET();
    printf("    · 绿色：入度为 0 / 已出队的事件，表示当前可以开工；\n");
    printf("    · 黄色：本步正在处理的事件；\n");
    printf("    · 红色：关键事件与关键活动，任何拖延都会导致工期延长。\n");
}

int main(void)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);   /* 控制台使用 UTF-8，保证中文正常显示 */
    SetConsoleTitleA("拓扑排序与关键路径可视化演示系统");
#endif

    buildSample();               /* 启动即载入样例，方便直接演示 */

    for (;;) {
        int choice = -1;

        printBanner();
        printMenu();

        if (!askInt("  请选择功能 (0-7): ", &choice)) {
            printf("  输入非法，请重新选择。\n");
            mySleep(600);
            continue;
        }

        switch (choice) {
        case 1:
            printf("\n");
            inputGraph();
            break;

        case 2:
            buildSample();
            printf("\n  已载入内置样例工程：9 个事件，11 条活动。\n");
            printf("  已知该网络关键路径为 V1->V2->V5->V7->V9，总工期 18。\n");
            break;

        case 3:
            showGraph();
            break;

        case 4:
            {
                int mode;
                if (!askInt("\n  演示方式 1=单步(按回车)  2=自动播放 : ", &mode)) mode = 1;
                topoDemo(mode == 2 ? 1 : 0);
            }
            break;

        case 5:
            if (computeCritical()) {
                showEventTable();
                showActivityTable();
                showCriticalPaths();
                clr(CLR_DIM);
                printf("\n  提示：执行「3. 查看网络结构」可看到红色标出的关键活动。\n");
                RESET();
            }
            break;

        case 6:
            fullDemo();
            break;

        case 7:
            modifyWeight();
            break;

        case 0:
            clr(CLR_OK);
            printf("\n  感谢使用，再见！\n");
            RESET();
            return 0;

        default:
            printf("  无效的选项，请输入 0-7。\n");
            break;
        }

        printf("\n");
        clr(CLR_DIM);
        printf("  按回车返回主菜单...");
        RESET();
        {
            char b[64];
            if (!fgets(b, sizeof b, stdin)) return 0;
        }
    }
    return 0;
}