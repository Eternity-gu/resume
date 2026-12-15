/* ================= storage.h  数据持久化 / 借阅记录 / 日志 ================= */
#ifndef STORAGE_H
#define STORAGE_H

#include "bst.h"

/* ---------- 书籍数据：books.dat（原子写入，损坏自动备份） ---------- */
int  storageLoad(Node **root);                      /* 返回载入条数，失败返回 -1 */
int  storageSave(Node *root);                       /* 0 成功，-1 失败 */
int  storageExportTxt(Node *root, const wchar_t *path, int *count);
int  storageImportTxt(Node **root, const wchar_t *path, int *added);

/* ------------------------- 借阅记录（内存 + 存盘） ------------------------- */
int   loanCount(void);
Loan *loanAt(int i);
void  loanAdd(const Loan *l);
int   loanReturnByBook(int bookId, Loan *out);      /* 归还一本，返回 1 成功 */
int   loanActiveCount(void);
void  loanReset(void);

/* 快照：用于撤销 */
Loan *loanSnapshot(int *n);
void  loanRestore(Loan *arr, int n);

/* ------------------------------ 操作日志 ------------------------------ */
void logInit(void);
void logWrite(const wchar_t *fmt, ...);

#endif /* STORAGE_H */
