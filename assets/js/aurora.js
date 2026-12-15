/* ===== 暗色单页简历：同页展开项目 + 读取仓库源码 ===== */
(function () {
  "use strict";

  var PROJECTS = [
  {
    "id": "todo",
    "idx": "01",
    "title": "简易待办任务管理器",
    "badge": "答辩项目",
    "sub": "双向链表 + 哈希表 + 大顶堆 · Win32 GDI 全自绘 · 零第三方图形库",
    "desc": "一个双击即用、无运行库依赖的 Windows 桌面待办程序。任务实体只分配一次，界面完全用 WM_PAINT 逐像素手绘，滚动、悬停、输入法候选框、折叠动画都自己处理。",
    "points": [
      "三套结构共享同一份数据：双向链表持有全部结点，哈希表做 ID→指针的 O(1) 索引，大顶堆只挂未完成任务并用 heapPos 记录堆内下标；改优先级或截止日期时原位上浮 / 下沉，不重建堆也不动链表。",
      "六种视图排序（紧急度、截止日期、优先级、创建时间、标题、时间分组），排序只作用于顶层任务，子任务始终跟随父任务。",
      "KMP 前缀表做标题 / 备注 / 标签的边打边筛，撤销栈支持多级 Ctrl+Z / Ctrl+Y。",
      "四列条件可叠加筛选（状态、优先级、截止年月、标签），生效条件在卡片头部显示为可单独关闭的标签。"
    ],
    "build": "gcc todo_pro.c -o todo_pro.exe -O2 -mwindows -lgdi32 -luser32 -limm32 -lmsimg32",
    "shots": [
      ["todo-list.jpg", "任务列表", "四列筛选 + 完成进度"],
      ["todo-dark.jpg", "深色主题", "整套配色一键切换"],
      ["todo-subtask.jpg", "父子任务", "子任务显示为 1.1 / 1.2"],
      ["todo-filter.jpg", "日期筛选", "年 → 月两级菜单"],
      ["todo-search.jpg", "KMP 搜索", "边打边筛不卡顿"],
      ["todo-empty.jpg", "空状态", "无任务时的插画页面"]
    ],
    "files": [
      ["todo_pro.c", "code/todo/todo_pro.c", "主程序：数据结构 + GDI 界面全部在这一个文件里"]
    ]
  },
  {
    "id": "topo",
    "idx": "02",
    "title": "拓扑排序 · 关键路径可视化",
    "badge": "图算法",
    "sub": "邻接表存 AOV/AOE 网 · Kahn 拓扑排序 · ve/vl 递推 · 控制台与 GDI 双版本",
    "desc": "把拓扑排序和关键路径算成一个看得见的过程：邻接表存图，Kahn 算法逐步出队，正向推 ve、逆向推 vl 求出 e / l 与时间余量，关键活动用红色粗箭头标出。",
    "points": [
      "一套算法两个前端：控制台版用彩色字符逐行打印入度表与出队过程，跨平台可编译；图形版用 GDI 画结点与带权活动边，支持拖拽、缩放与自动分层排布。",
      "支持动画演示与单步讲解，每一步的入度变化、栈 / 队列状态同步高亮。",
      "求拓扑序列前先做环形检测，遇到非 DAG 直接定位并提示成环的边，而不是给出一个错误结果。",
      "ve / vl / e / l / 时间余量参数表可导出，写报告核对时直接对照。"
    ],
    "build": "gcc topo_gui.c -o topo_gui.exe -O2 -mwindows -lgdi32 -luser32",
    "shots": [
      ["topo-critical.jpg", "关键路径", "红色粗箭头标注关键活动"],
      ["topo-anim.jpg", "动画演示", "Kahn 逐步出队"],
      ["topo-input.jpg", "图数据输入", "按邻接表录入边与权值"],
      ["topo-result.jpg", "计算结果", "ve / vl / e / l 一览"],
      ["topo-cycle.jpg", "环形检测", "非 DAG 时定位成环边"],
      ["topo-table.jpg", "参数表", "关键活动可导出"]
    ],
    "files": [
      ["topo_critical_path.c", "code/topo/topo_critical_path.c", "控制台版：彩色字符打印全过程，跨平台"],
      ["topo_gui.c", "code/topo/topo_gui.c", "图形版：Win32 + GDI 画布、拖拽缩放、分层排布"]
    ]
  },
  {
    "id": "bst",
    "idx": "03",
    "title": "书籍借阅管理系统",
    "badge": "树结构",
    "sub": "AVL 平衡二叉搜索树 · 四种旋转 · 三层拆分 · 树形可视化",
    "desc": "以 AVL 平衡二叉搜索树组织馆藏，插入与删除按四种情况旋转维持平衡，树高稳定在 O(log n)；外层套借阅业务与文件持久化，再用 GDI 把整棵树画出来，结构是否失衡一眼可见。",
    "points": [
      "代码三层拆开：数据层 bst.c 只负责树，持久化层 storage.c 管 books.dat 与借阅记录，界面层 gui.c 只调用前两层接口，互不越界。",
      "编译时加 -DUSE_AVL=0 就退化成普通 BST，同一组数据能直接对比两种树的高度与查找次数。",
      "算法用独立自测程序 test_core.c 验证，不必开窗口点按钮就能跑通插入 / 删除 / 遍历。",
      "删除结点要处理后继替换与回溯再平衡，是四种旋转里最容易写错的一处。"
    ],
    "build": "gcc gui.c bst.c storage.c -o bst.exe -O2 -mwindows -lgdi32 -luser32",
    "shots": [
      ["bst-tree.jpg", "树形结构", "GDI 递归布局，失衡一眼可见"],
      ["bst-list.jpg", "书目列表", "借阅状态与库存"],
      ["bst-record.jpg", "借阅记录", "books.dat 持久化"]
    ],
    "files": [
      ["bst.h", "code/bst/bst.h", "数据层接口：树结点与操作声明"],
      ["bst.c", "code/bst/bst.c", "数据层实现：四种旋转、插入、删除再平衡"],
      ["storage.h", "code/bst/storage.h", "持久化层接口"],
      ["storage.c", "code/bst/storage.c", "持久化层实现：books.dat 读写与借阅记录"],
      ["gui.c", "code/bst/gui.c", "界面层：Win32 + GDI 树形递归绘制"],
      ["test_core.c", "code/bst/test_core.c", "算法自测：不开窗口验证树结构"]
    ]
  }
];

  /* ---------- 高亮 ---------- */
  var KW = /^(auto|break|case|char|const|continue|default|do|double|else|enum|extern|float|for|goto|if|inline|int|long|register|restrict|return|short|signed|sizeof|static|struct|switch|typedef|union|unsigned|void|volatile|while|_Bool|bool|true|false|NULL|WINAPI|CALLBACK|LRESULT|WPARAM|LPARAM|WINBASEAPI|FORCEINLINE)$/;
  var TY = /^(HWND|HDC|HBRUSH|HPEN|HFONT|HINSTANCE|HICON|HCURSOR|HMENU|RECT|POINT|COLORREF|MSG|WNDCLASSEX|PAINTSTRUCT|TRACKMOUSEEVENT|BITMAPINFO|SIZE|LPSTR|LPCSTR|LPWSTR|LPCWSTR|LPVOID|UINT|DWORD|WORD|BYTE|BOOL|ATOM|LONG|ULONG|SHORT|FLOAT|INT|TCHAR|FILE|size_t|time_t|va_list|wchar_t|uint32_t|int64_t)$/;

  function esc(s) {
    return s.replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
  }
  function span(cls, text) {
    return '<span class="' + cls + '">' + text.split("\n").join("</span>\n<span class=" + cls + ">") + "</span>";
  }
  function highlight(src) {
    var re = /\/\/[^\n]*|\/\*[\s\S]*?\*\/|"(?:\\.|[^"\\\n])*"|'(?:\\.|[^'\\\n])*'|^[ \t]*#[^\n]*|\b0[xX][0-9a-fA-F]+\b|\b\d+(?:\.\d+)?[uUlLfF]*\b|\b[A-Za-z_]\w*\b/gm;
    var out = "", last = 0, m;
    while ((m = re.exec(src)) !== null) {
      if (m.index > last) out += esc(src.slice(last, m.index));
      var t = m[0], cls = "";
      if (t.charAt(0) === "/" && (t.charAt(1) === "/" || t.charAt(1) === "*")) cls = "cm";
      else if (t.charAt(0) === '"') cls = "st";
      else if (t.charAt(0) === "'") cls = "ch";
      else if (t.charAt(0) === "#") cls = "pp";
      else if (/^0[xX]/.test(t) || /^\d/.test(t)) cls = "nu";
      else if (KW.test(t)) cls = "kw";
      else if (TY.test(t)) cls = "ty";
      out += cls ? span(cls, esc(t)) : esc(t);
      last = m.index + t.length;
    }
    out += esc(src.slice(last));
    return out;
  }

  /* ---------- 渲染项目 ---------- */
  function el(html) {
    var d = document.createElement("div");
    d.innerHTML = html;
    return d.firstElementChild;
  }

  function itemHTML(p) {
    var thumbs = p.shots.map(function (s, i) {
      return '<button type="button" class="thumb' + (i === 0 ? " is-active" : "") +
        '" data-src="assets/img/' + s[0] + '" data-cap="' + s[1] + '" data-sub="' + s[2] + '">' +
        '<img src="assets/img/' + s[0] + '" alt="' + s[1] + '" loading="lazy">' +
        '<span class="thumb-cap">' + s[1] + "</span></button>";
    }).join("");

    var points = p.points.map(function (t) { return "<li><span>" + t + "</span></li>"; }).join("");

    var tabs = p.files.map(function (f, i) {
      return '<button type="button" class="vtab' + (i === 0 ? " is-active" : "") + '" data-file="' + i + '">' + f[0] + "</button>";
    }).join("");

    var gh = "https://github.com/Eternity-gu/resume/tree/main/" + p.files[0][1].split("/").slice(0, 2).join("/");

    return '<article class="item" data-id="' + p.id + '">' +
      '<h3 class="item-head"><button type="button" class="head-btn" aria-expanded="false" aria-controls="panel-' + p.id + '">' +
        '<span class="idx">' + p.idx + "</span>" +
        '<span class="head-main">' +
          '<span class="head-title">' + p.title + '<em class="badge">' + p.badge + "</em></span>" +
          '<span class="head-sub">' + p.sub + "</span>" +
        "</span>" +
        '<span class="head-tags"><i>C</i><i>' + p.files.length + " 个文件</i></span>" +
        '<span class="chev" aria-hidden="true"></span>' +
      "</button></h3>" +
      '<div class="panel" id="panel-' + p.id + '"><div class="panel-inner"><div class="panel-body">' +
        '<div class="shot-area">' +
          '<figure class="shot-main"><img id="shot-' + p.id + '" src="assets/img/' + p.shots[0][0] + '" alt="' + p.shots[0][1] + '" loading="lazy">' +
            '<figcaption><b id="cap-' + p.id + '">' + p.shots[0][1] + '</b><span id="sub-' + p.id + '">' + p.shots[0][2] + "</span></figcaption>" +
          "</figure>" +
          '<div class="shot-thumbs">' + thumbs + "</div>" +
        "</div>" +
        '<div class="info">' +
          '<p class="desc">' + p.desc + "</p>" +
          '<ul class="points">' + points + "</ul>" +
          '<div class="chips"><i>' + p.files.length + " 个源文件</i>" +
            '<span class="chip-gh"><a href="' + gh + '" target="_blank" rel="noopener">GitHub 源码目录 ↗</a></span></div>' +
        "</div>" +
        '<div class="viewer" data-id="' + p.id + '">' +
          '<div class="vbar"><div class="vtabs">' + tabs + "</div>" +
            '<div class="vacts"><span class="loc">未加载</span>' +
              '<button type="button" data-act="copy">复制</button>' +
              '<button type="button" data-act="dl">下载</button></div></div>' +
          '<p class="vnote"></p>' +
          '<div class="code-shell"><pre class="gutter" aria-hidden="true"></pre><pre class="code"><code></code></pre></div>' +
        "</div>" +
        '<div class="build"><span class="k">编译</span><code>' + p.build + "</code></div>" +
      "</div></div></div></article>";
  }

  var accordion = document.getElementById("accordion");
  PROJECTS.forEach(function (p) { accordion.appendChild(el(itemHTML(p))); });

  /* ---------- 查看器：按需读取仓库里的源码 ---------- */
  function setupViewer(viewer) {
    var pid = viewer.getAttribute("data-id");
    var project = PROJECTS.filter(function (p) { return p.id === pid; })[0];
    var files = project.files;
    var tabs = viewer.querySelectorAll(".vtab");
    var gutter = viewer.querySelector(".gutter");
    var codeEl = viewer.querySelector(".code code");
    var loc = viewer.querySelector(".loc");
    var vnote = viewer.querySelector(".vnote");
    var shell = viewer.querySelector(".code-shell");
    var cache = {};
    var current = 0;

    function fail(msg, idx) {
      var f = files[idx];
      codeEl.innerHTML = "";
      gutter.innerHTML = "";
      var tip = document.createElement("div");
      tip.className = "code-tip";
      tip.innerHTML = msg + '<br><a href="' + f[1] + '">打开源码文件</a> · <a href="' +
        "https://github.com/Eternity-gu/resume/blob/main/" + f[1] + '" target="_blank" rel="noopener">GitHub 原文 ↗</a>';
      shell.parentNode.insertBefore(tip, shell.nextSibling);
      loc.textContent = f[0];
      vnote.textContent = f[2];
    }

    function paint(idx) {
      current = idx;
      var f = files[idx];
      for (var i = 0; i < tabs.length; i++) tabs[i].classList.toggle("is-active", i === idx);
      vnote.textContent = f[2];
      var oldTip = shell.parentNode.querySelector(".code-tip");
      if (oldTip) oldTip.remove();

      if (cache[idx]) {
        gutter.innerHTML = cache[idx].gutter;
        codeEl.innerHTML = cache[idx].code;
        loc.textContent = cache[idx].loc;
        shell.scrollTop = 0;
        return;
      }

      loc.textContent = "加载中…";
      gutter.innerHTML = "";
      codeEl.innerHTML = "";

      fetch(f[1], { cache: "force-cache" })
        .then(function (r) {
          if (!r.ok) throw new Error("HTTP " + r.status);
          return r.text();
        })
        .then(function (text) {
          var body = text.replace(/\s+$/, "").replace(/\r\n/g, "\n");
          var lines = body.split("\n");
          var nums = [];
          for (var n = 0; n < lines.length; n++) nums.push(n + 1);
          cache[idx] = {
            gutter: nums.join("\n"),
            code: highlight(body),
            text: text,
            loc: f[0] + " · " + lines.length.toLocaleString() + " 行 · " + Math.round(new Blob([text]).size / 1024) + " KB"
          };
          if (current === idx) {
            gutter.innerHTML = cache[idx].gutter;
            codeEl.innerHTML = cache[idx].code;
            loc.textContent = cache[idx].loc;
            shell.scrollTop = 0;
          }
        })
        .catch(function () {
          fail("浏览器在本地文件模式下不允许读取源码文件。请通过在线网址访问本页，或直接打开下面的链接。", idx);
        });
    }

    for (var i = 0; i < tabs.length; i++) {
      (function (i) {
        tabs[i].addEventListener("click", function () { paint(i); });
      })(i);
    }

    viewer.querySelector('[data-act="copy"]').addEventListener("click", function () {
      var btn = this;
      var text = cache[current] && cache[current].text;
      if (!text) { btn.textContent = "尚未加载"; setTimeout(function () { btn.textContent = "复制"; }, 1200); return; }
      function done() { btn.textContent = "已复制"; setTimeout(function () { btn.textContent = "复制"; }, 1400); }
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(done, fallback);
      } else { fallback(); }
      function fallback() {
        var ta = document.createElement("textarea");
        ta.value = text;
        ta.style.position = "fixed";
        ta.style.opacity = "0";
        document.body.appendChild(ta);
        ta.select();
        try { document.execCommand("copy"); done(); } catch (e) { btn.textContent = "复制失败"; }
        document.body.removeChild(ta);
      }
    });

    viewer.querySelector('[data-act="dl"]').addEventListener("click", function () {
      var f = files[current];
      var text = cache[current] && cache[current].text;
      if (!text) { return; }
      var blob = new Blob([text], { type: "text/plain;charset=utf-8" });
      var url = URL.createObjectURL(blob);
      var a = document.createElement("a");
      a.href = url;
      a.download = f[0];
      document.body.appendChild(a);
      a.click();
      document.body.removeChild(a);
      setTimeout(function () { URL.revokeObjectURL(url); }, 2000);
    });

    viewer._paint = paint;
    viewer._loaded = false;
  }

  /* ---------- 截图切换 ---------- */
  function setupShots(item) {
    var id = item.getAttribute("data-id");
    var main = item.querySelector("#shot-" + id);
    var cap = item.querySelector("#cap-" + id);
    var sub = item.querySelector("#sub-" + id);
    var thumbs = item.querySelectorAll(".thumb");
    for (var i = 0; i < thumbs.length; i++) {
      (function (btn) {
        btn.addEventListener("click", function () {
          for (var j = 0; j < thumbs.length; j++) thumbs[j].classList.remove("is-active");
          btn.classList.add("is-active");
          main.style.opacity = "0";
          var src = btn.getAttribute("data-src");
          var img = new Image();
          img.onload = function () {
            main.src = src;
            main.alt = btn.getAttribute("data-cap");
            main.style.opacity = "1";
          };
          img.src = src;
          cap.textContent = btn.getAttribute("data-cap");
          sub.textContent = btn.getAttribute("data-sub");
        });
      })(thumbs[i]);
    }
  }

  /* ---------- 手风琴 ---------- */
  var items = document.querySelectorAll(".item");

  function openItem(item) {
    item.classList.add("open");
    item.querySelector(".head-btn").setAttribute("aria-expanded", "true");
    var viewer = item.querySelector(".viewer");
    if (viewer && !viewer._loaded) {
      viewer._paint(0);
      viewer._loaded = true;
    }
  }
  function closeItem(item) {
    item.classList.remove("open");
    item.querySelector(".head-btn").setAttribute("aria-expanded", "false");
  }

  for (var i = 0; i < items.length; i++) {
    (function (item) {
      item.querySelector(".head-btn").addEventListener("click", function () {
        var isOpen = item.classList.contains("open");
        for (var k = 0; k < items.length; k++) if (items[k] !== item) closeItem(items[k]);
        if (isOpen) closeItem(item); else openItem(item);
      });
      setupShots(item);
      setupViewer(item.querySelector(".viewer"));
    })(items[i]);
  }

  if (items.length) openItem(items[0]);
})();
