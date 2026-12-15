/* ================== bst.c  二叉搜索树 / AVL 平衡树实现 ================== */
#include "bst.h"
#include <stdlib.h>
#include <string.h>

#ifndef USE_AVL
#define USE_AVL 1
#endif

static int  g_cmp = 0;      /* 最近一次查找的比较次数 */
static long g_rot = 0;      /* 累计旋转次数 */

/* ------------------------------ 基础 ------------------------------ */
static int nodeH(Node *t) { return t ? t->height : 0; }

static void updH(Node *t)
{
    int a, b;
    if (!t) return;
    a = nodeH(t->lc);
    b = nodeH(t->rc);
    t->height = (a > b ? a : b) + 1;
}

#if USE_AVL
static int bfOf(Node *t)
{
    return t ? nodeH(t->lc) - nodeH(t->rc) : 0;
}

static Node *rotRight(Node *y)
{
    Node *x;
    if (!y || !y->lc) return y;
    x = y->lc;
    y->lc = x->rc;
    x->rc = y;
    updH(y);
    updH(x);
    g_rot++;
    return x;
}

static Node *rotLeft(Node *x)
{
    Node *y;
    if (!x || !x->rc) return x;
    y = x->rc;
    x->rc = y->lc;
    y->lc = x;
    updH(x);
    updH(y);
    g_rot++;
    return y;
}
#endif

/* 插入/删除后统一平衡入口 */
static Node *rebalance(Node *t)
{
    int bf;
    if (!t) return NULL;
    updH(t);
#if USE_AVL
    bf = bfOf(t);
    if (bf > 1) {
        if (bfOf(t->lc) < 0) t->lc = rotLeft(t->lc);   /* LR */
        return rotRight(t);                             /* LL */
    }
    if (bf < -1) {
        if (bfOf(t->rc) > 0) t->rc = rotRight(t->rc);   /* RL */
        return rotLeft(t);                              /* RR */
    }
#else
    (void)bf;
#endif
    return t;
}

static Node *makeNode(Book b)
{
    Node *p = (Node *)malloc(sizeof(Node));
    if (!p) abort();
    p->data   = b;
    p->lc     = p->rc = NULL;
    p->height = 1;
    return p;
}

/* ------------------------------ 插入 ------------------------------ */
Node *bstInsert(Node *t, Book b, int *ok)
{
    if (!t) {
        *ok = 1;
        return makeNode(b);
    }
    if (b.id < t->data.id)
        t->lc = bstInsert(t->lc, b, ok);
    else if (b.id > t->data.id)
        t->rc = bstInsert(t->rc, b, ok);
    else {
        *ok = 0;
        return t;
    }
    return rebalance(t);
}

/* ------------------------------ 查找 ------------------------------ */
Node *bstSearchEx(Node *t, int id, int *cmp)
{
    int c = 0;
    Node *p = t;

    while (p) {
        c++;
        if (id == p->data.id) break;
        p = (id < p->data.id) ? p->lc : p->rc;
    }
    g_cmp = c;
    if (cmp) *cmp = c;
    return p;
}

/* ------------------------------ 删除 ------------------------------ */
static Node *delRec(Node *t, int id, int *found)
{
    Node *child, *succ;
    int dummy = 0;

    if (!t) return NULL;

    if (id < t->data.id) {
        t->lc = delRec(t->lc, id, found);
    } else if (id > t->data.id) {
        t->rc = delRec(t->rc, id, found);
    } else {
        *found = 1;
        if (!t->lc || !t->rc) {
            child = t->lc ? t->lc : t->rc;
            free(t);
            return child;
        }
        succ = t->rc;
        while (succ->lc) succ = succ->lc;
        t->data = succ->data;
        t->rc = delRec(t->rc, succ->data.id, &dummy);
        return rebalance(t);
    }
    return rebalance(t);
}

/* 对外接口：返回新的树根，*ok 表示是否真的删到了结点 */
Node *bstDelete(Node *t, int id, int *ok)
{
    int found = 0;
    t = delRec(t, id, &found);
    if (ok) *ok = found;
    return t;
}

/* ------------------------------ 遍历 ------------------------------ */
void bstInOrder(Node *t, void (*fn)(Book *, void *), void *ctx)
{
    if (!t) return;
    bstInOrder(t->lc, fn, ctx);
    fn(&t->data, ctx);
    bstInOrder(t->rc, fn, ctx);
}

void bstPreOrder(Node *t, void (*fn)(Book *, void *), void *ctx)
{
    if (!t) return;
    fn(&t->data, ctx);
    bstPreOrder(t->lc, fn, ctx);
    bstPreOrder(t->rc, fn, ctx);
}

/* ------------------------------ 统计 ------------------------------ */
int bstCount(Node *t)
{
    return t ? bstCount(t->lc) + bstCount(t->rc) + 1 : 0;
}

int bstHeight(Node *t)
{
    return t ? t->height : 0;
}

int bstSumTotal(Node *t)
{
    return t ? bstSumTotal(t->lc) + bstSumTotal(t->rc) + t->data.total : 0;
}

int bstCountBorrowed(Node *t)
{
    return t ? bstCountBorrowed(t->lc) + bstCountBorrowed(t->rc) + t->data.borrowed : 0;
}

void bstFree(Node *t)
{
    if (!t) return;
    bstFree(t->lc);
    bstFree(t->rc);
    free(t);
}

int bstLastCompare(void)  { return g_cmp; }
long bstTotalRotations(void) { return g_rot; }
void bstResetStats(void)  { g_cmp = 0; g_rot = 0; }
