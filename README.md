# 数据结构课程设计 · 个人作品集

一个纯静态的个人简历 / 作品集站点，部署在 GitHub Pages 上，用来展示数据结构课程设计的三个项目，并支持在线阅读完整源代码。

线上地址：**https://eternity-gu.github.io/resume/**

## 三个项目

| 序号 | 项目 | 核心技术 | 源码 |
| --- | --- | --- | --- |
| 01 | 简易待办任务管理器（答辩项目） | 双向链表 + 哈希表 + 大顶堆 + KMP，Win32 GDI 自绘 | `code/todo/todo_pro.c` |
| 02 | 拓扑排序 · 关键路径可视化 | 邻接表 + Kahn 拓扑排序 + ve/vl 递推 | `code/topo/` |
| 03 | 书籍借阅管理系统 | AVL 平衡二叉搜索树 + 四种旋转 + 文件持久化 | `code/bst/` |

## 目录结构

```
index.html              首页简历（项目卡片）
projects/todo.html      待办任务管理器详情 + 源码阅读
projects/topo.html      拓扑排序与关键路径详情 + 源码阅读
projects/bst.html       书籍借阅管理详情 + 源码阅读
assets/css/style.css    全站样式（无框架）
assets/js/main.js       导航、进场动画、复制命令
assets/js/code-viewer.js 源码查看器（轻量 C 语法着色）
assets/img/             界面截图（已压缩）
code/                   三个项目的完整源代码
```

## 本地预览

源码查看器用 `fetch` 读取 `code/` 下的文件，需要 HTTP 环境，直接双击 `index.html` 只能看到页面、看不到代码：

```bash
python -m http.server 8000
# 打开 http://localhost:8000
```

## 后续待补充

按计划先完成「项目展示 + 公网网址」两项，以下内容留在 `index.html` 中待补：

- [ ] 姓名（hero 区的 `name-slot`）
- [ ] 班级 · 学号
- [ ] 奖项荣誉
- [ ] 技能与自我评价
- [ ] 联系方式（邮箱 / GitHub）
