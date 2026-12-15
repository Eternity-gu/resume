/* ===================== bst.h  二叉搜索树 / AVL 接口 ===================== */
#ifndef BST_H
#define BST_H

#include <wchar.h>

#define NAME_LEN   64
#define AUTHOR_LEN 40

/* 书籍 */
typedef struct {
    int     id;
    wchar_t name[NAME_LEN];
    wchar_t author[AUTHOR_LEN];
    int     total;
    int     borrowed;
} Book;

/* 树结点（height 用于 AVL 平衡判断） */
typedef struct Node {
    Book        data;
    struct Node *lc;
    struct Node *rc;
    int         height;
} Node;

/* 借阅记录 */
typedef struct {
    int     id;                       /* 记录号，自增 */
    int     bookId;
    wchar_t reader[32];               /* 借阅人 */
    wchar_t borrowDate[16];           /* 借出日期 YYYY-MM-DD */
    wchar_t dueDate[16];              /* 应还日期 YYYY-MM-DD */
    int     returned;                 /* 0=在借 1=已归还 */
} Loan;

/* 树的增删查 */
Node *bstInsert(Node *t, Book b, int *ok);
Node *bstSearchEx(Node *t, int id, int *cmp);
Node *bstDelete(Node *t, int id, int *ok);

/* 统计与遍历 */
int   bstCount(Node *t);
int   bstHeight(Node *t);
int   bstCountBorrowed(Node *t);
int   bstSumTotal(Node *t);
void  bstFree(Node *t);
void  bstInOrder(Node *t, void (*fn)(Book *, void *), void *ctx);
void  bstPreOrder(Node *t, void (*fn)(Book *, void *), void *ctx);

/* 性能统计 */
int   bstLastCompare(void);       /* 最近一次查找的比较次数 */
long  bstTotalRotations(void);    /* 累计旋转次数 */
void  bstResetStats(void);

#endif /* BST_H */
