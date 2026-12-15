(function () {
  "use strict";

  var esc = function (s) {
    return String(s).replace(/&/g, "&amp;").replace(/</g, "&lt;").replace(/>/g, "&gt;");
  };
  function pad(n) { return n < 10 ? "0" + n : "" + n; }
  function todayStr() {
    var d = new Date();
    return d.getFullYear() + "-" + pad(d.getMonth() + 1) + "-" + pad(d.getDate());
  }
  function mmdd(s) { return s ? String(s).slice(5) : "无期限"; }
  function el(html) {
    var d = document.createElement("div");
    d.innerHTML = html.trim();
    return d.firstElementChild;
  }

  /* ======================= 01 待办任务管理器 ======================= */

  function initTodo(body) {
    var seed = [
      { t: "数据结构课程设计报告", c: "课程", p: 0, due: "2026-12-20" },
      { t: "复习 AVL 四种旋转", c: "复习", p: 1, due: "2026-12-18" },
      { t: "拓扑排序演示脚本排练", c: "答辩", p: 0, due: "2026-12-19" },
      { t: "整理待办系统运行截图", c: "材料", p: 1, due: "2026-12-21" },
      { t: "补写实验报告附录源码", c: "材料", p: 2, due: "2026-12-22" },
      { t: "打印答辩材料", c: "生活", p: 2, due: "2026-12-17" }
    ];
    var st = { seq: 0, list: [], undo: [], filter: "all", q: "", heap: null };
    seed.forEach(function (s) {
      st.list.push({ id: ++st.seq, t: s.t, c: s.c, p: s.p, due: s.due, done: false });
    });

    body.innerHTML =
      '<div class="app">' +
        '<div class="app-bar"><span class="t">待办任务管理器 v2.0</span>' +
          '<span class="sp"></span><span>纯 C · 双向链表 + 哈希表 + 大顶堆</span>' +
          '<button type="button" class="btn" data-theme>浅色主题</button></div>' +
        '<div class="app-body">' +
          '<div class="app-main">' +
            '<div class="row-tools">' +
              '<input class="field" data-q placeholder="搜索标题 / 分类" style="flex:1;min-width:110px">' +
              '<button type="button" class="btn pri" data-new>＋ 新建</button>' +
              '<button type="button" class="btn" data-top>取最紧急</button>' +
              '<button type="button" class="btn" data-undo>撤销</button>' +
            "</div>" +
            '<div data-newrow></div>' +
            '<div class="todo-list" data-list></div>' +
            '<div class="row-tools" style="margin-top:9px;margin-bottom:0">' +
              '<button type="button" class="btn pri" data-f="all">全部</button>' +
              '<button type="button" class="btn" data-f="open">未完成</button>' +
              '<button type="button" class="btn" data-f="done">已完成</button>' +
              '<span style="margin-left:auto;font-size:11px;color:var(--dim2);font-family:var(--mono)" data-hint>按优先级 + 截止日排序</span>' +
            "</div>" +
          "</div>" +
          '<div class="app-side">' +
            '<div class="stat-grid">' +
              '<div class="stat"><b data-s1>0</b><span>未完成</span></div>' +
              '<div class="stat"><b data-s2>0</b><span>今日到期</span></div>' +
              '<div class="stat"><b data-s3>0</b><span>已完成</span></div>' +
              '<div class="stat"><b data-s4>0</b><span>任务总数</span></div>' +
            "</div>" +
            '<div class="heap-tip" data-heap>点「取最紧急」，用大顶堆在未完成任务里弹出优先级最高、截止最早的一条。</div>' +
          "</div>" +
        "</div>" +
      "</div>";

    var app = body.querySelector(".app");
    var listEl = body.querySelector("[data-list]");
    var newRow = body.querySelector("[data-newrow]");
    var heapBox = body.querySelector("[data-heap]");

    function snap() {
      st.undo.push(JSON.stringify(st.list));
      if (st.undo.length > 40) st.undo.shift();
    }
    function priName(p) { return p === 0 ? "高" : p === 1 ? "中" : "低"; }
    function priCls(p) { return p === 0 ? "pri-h" : p === 1 ? "pri-m" : "pri-l"; }

    function sorted(list) {
      return list.slice().sort(function (a, b) {
        if (a.done !== b.done) return a.done ? 1 : -1;
        if (a.p !== b.p) return a.p - b.p;
        return String(a.due).localeCompare(String(b.due));
      });
    }

    function render() {
      var q = st.q.trim().toLowerCase();
      var list = st.list.filter(function (x) {
        if (st.filter === "open" && x.done) return false;
        if (st.filter === "done" && !x.done) return false;
        if (q && (x.t.toLowerCase().indexOf(q) < 0 && x.c.toLowerCase().indexOf(q) < 0)) return false;
        return true;
      });
      list = sorted(list);

      listEl.innerHTML = list.length
        ? list.map(function (x) {
            return '<div class="todo-item' + (x.done ? " done" : "") + '" data-tid="' + x.id + '">' +
              '<button type="button" class="chk' + (x.done ? " on" : "") + '" data-chk="' + x.id + '" aria-label="切换完成">' + (x.done ? "✓" : "") + "</button>" +
              '<span class="t-main"><span class="t-title">' + esc(x.t) + "</span>" +
                '<span class="t-meta"><span class="t-pri ' + priCls(x.p) + '"><i></i>' + priName(x.p) + "</span>" +
                "<span>" + esc(x.c) + "</span><span>" + mmdd(x.due) + " 截止</span></span></span>" +
              '<button type="button" class="t-del" data-del="' + x.id + '" title="删除">×</button>' +
              "</div>";
          }).join("")
        : '<div style="padding:26px 8px;text-align:center;color:var(--dim2);font-size:12px">没有符合条件的任务</div>';

      var open = st.list.filter(function (x) { return !x.done; }).length;
      var tod = st.list.filter(function (x) { return !x.done && x.due === todayStr(); }).length;
      body.querySelector("[data-s1]").textContent = open;
      body.querySelector("[data-s2]").textContent = tod;
      body.querySelector("[data-s3]").textContent = st.list.length - open;
      body.querySelector("[data-s4]").textContent = st.list.length;
      Array.prototype.forEach.call(body.querySelectorAll("[data-f]"), function (b) {
        b.classList.toggle("pri", b.getAttribute("data-f") === st.filter);
      });
    }

    /* 大顶堆：优先级高者在上，同级比截止日 */
    function heapTop(list) {
      var h = list.slice();
      function better(a, b) {
        if (a.p !== b.p) return a.p < b.p;
        return String(a.due) < String(b.due);
      }
      function sift(i, n) {
        for (;;) {
          var l = i * 2 + 1, r = l + 1, m = i;
          if (l < n && better(h[l], h[m])) m = l;
          if (r < n && better(h[r], h[m])) m = r;
          if (m === i) return;
          var t = h[i]; h[i] = h[m]; h[m] = t;
          i = m;
        }
      }
      for (var i = (h.length >> 1) - 1; i >= 0; i--) sift(i, h.length);
      return h[0];
    }

    body.addEventListener("click", function (e) {
      var t = e.target;
      if (t.hasAttribute("data-theme")) {
        app.classList.toggle("light");
        t.textContent = app.classList.contains("light") ? "深色主题" : "浅色主题";
        return;
      }
      if (t.hasAttribute("data-chk")) {
        var id = +t.getAttribute("data-chk");
        snap();
        st.list.forEach(function (x) { if (x.id === id) x.done = !x.done; });
        render();
        return;
      }
      if (t.hasAttribute("data-del")) {
        var did = +t.getAttribute("data-del");
        snap();
        st.list = st.list.filter(function (x) { return x.id !== did; });
        render();
        return;
      }
      if (t.hasAttribute("data-f")) {
        st.filter = t.getAttribute("data-f");
        render();
        return;
      }
      if (t.hasAttribute("data-undo")) {
        if (!st.undo.length) { heapBox.innerHTML = "撤销栈是空的，没有可回退的操作。"; return; }
        st.list = JSON.parse(st.undo.pop());
        render();
        heapBox.innerHTML = "已撤销上一步操作，栈内还剩 <b>" + st.undo.length + "</b> 条记录。";
        return;
      }
      if (t.hasAttribute("data-top")) {
        var open = st.list.filter(function (x) { return !x.done; });
        if (!open.length) { heapBox.innerHTML = "没有未完成任务，堆是空的。"; return; }
        var top = heapTop(open);
        heapBox.innerHTML = "大顶堆弹出：<b>" + esc(top.t) + "</b><br>优先级 " + priName(top.p) +
          " · " + mmdd(top.due) + " 截止 · 堆内 " + open.length + " 条任务参与比较。";
        listEl.querySelectorAll(".todo-item").forEach(function (r) {
          r.style.background = r.getAttribute("data-tid") === String(top.id) ? "rgba(47,227,165,.14)" : "";
        });
        return;
      }
      if (t.hasAttribute("data-new")) {
        if (newRow.firstElementChild) return;
        newRow.appendChild(el(
          '<div class="new-row">' +
            '<input class="field" data-nt placeholder="任务标题" style="flex:1;min-width:100px">' +
            '<select class="field" data-np><option value="0">高</option><option value="1" selected>中</option><option value="2">低</option></select>' +
            '<input class="field" type="date" data-nd value="' + todayStr() + '">' +
            '<button type="button" class="btn pri" data-nok>添加</button>' +
            '<button type="button" class="btn" data-nno>取消</button>' +
          "</div>"
        ));
        newRow.querySelector("[data-nt]").focus();
        return;
      }
      if (t.hasAttribute("data-nno")) { newRow.innerHTML = ""; return; }
      if (t.hasAttribute("data-nok")) {
        var box = newRow.querySelector("[data-nt]");
        var name = box.value.trim();
        if (!name) { box.focus(); return; }
        snap();
        st.list.push({
          id: ++st.seq, t: name,
          c: "未分类",
          p: +newRow.querySelector("[data-np]").value,
          due: newRow.querySelector("[data-nd]").value || todayStr(),
          done: false
        });
        newRow.innerHTML = "";
        st.filter = "all";
        render();
        return;
      }
    });

    body.addEventListener("input", function (e) {
      if (e.target.hasAttribute("data-q")) { st.q = e.target.value; render(); }
    });

    body.addEventListener("keydown", function (e) {
      if (e.key === "Enter" && e.target.hasAttribute("data-nt")) {
        var b = newRow.querySelector("[data-nok]");
        if (b) b.click();
      }
    });

    render();
  }

  /* ======================= 02 拓扑排序 · 在线编译 ======================= */

  var ANSI = {
    30: "ansi-black", 31: "ansi-red", 32: "ansi-green", 33: "ansi-yellow",
    34: "ansi-blue", 35: "ansi-magenta", 36: "ansi-cyan", 37: "ansi-white",
    90: "ansi-bright-black", 91: "ansi-bright-red", 92: "ansi-bright-green", 93: "ansi-bright-yellow",
    94: "ansi-bright-blue", 95: "ansi-bright-magenta", 96: "ansi-bright-cyan", 97: "ansi-bright-white"
  };

  function ansiToHTML(raw) {
    var text = String(raw).replace(/\r/g, "");
    var parts = text.split(/\u001b\[([0-9;]*)m/);
    var out = "";
    var cls = [];
    for (var i = 0; i < parts.length; i++) {
      if (i % 2 === 0) {
        if (parts[i]) {
          var safe = esc(parts[i]);
          out += cls.length ? '<span class="' + cls.join(" ") + '">' + safe + "</span>" : safe;
        }
      } else {
        var codes = parts[i].split(";").filter(Boolean).map(Number);
        if (!codes.length || codes[0] === 0) { cls = []; continue; }
        codes.forEach(function (c) {
          if (c === 1) { if (cls.indexOf("ansi-b") < 0) cls.push("ansi-b"); }
          else if (c === 2) { if (cls.indexOf("ansi-dim") < 0) cls.push("ansi-dim"); }
          else if (ANSI[c]) { cls = cls.filter(function (x) { return x.indexOf("ansi-") !== 0 || x === "ansi-b" || x === "ansi-dim"; }); cls.push(ANSI[c]); }
        });
      }
    }
    return out;
  }

  function initTopo(body) {
    body.innerHTML =
      '<p class="run-note">这个项目是跨平台 C（控制台版），可以在浏览器里<b>真编译真运行</b>：源码会送到在线 gcc 13 编译，再执行，下面是真实输出。' +
        "图形版依赖 Win32 / GDI，只能在 Windows 上跑，可看上方截图。</p>" +
      '<div class="term">' +
        '<div class="term-bar"><span class="dot"></span>' +
          '<span class="tt">gcc-13.2.0 · -O2 · topo_critical_path.c</span>' +
          '<div class="term-acts">' +
            '<button type="button" data-mi="5">关键路径</button>' +
            '<button type="button" data-mi="3">网络结构</button>' +
            '<button type="button" data-mi="4">分步演示</button>' +
            '<button type="button" data-mi="6">完整演示</button>' +
            '<button type="button" class="go" data-go>▶ 编译并运行</button>' +
          "</div>" +
        "</div>" +
        '<div class="stdin-wrap"><label>标准输入 stdin（0 退出）</label>' +
          '<textarea spellcheck="false" data-stdin>5&#10;&#10;0</textarea></div>' +
        '<pre class="term-out" data-out>点「编译并运行」，会用 gcc 13 编译这份源码并执行。</pre>' +
      "</div>";

    var ta = body.querySelector("[data-stdin]");
    var out = body.querySelector("[data-out]");
    var goBtn = body.querySelector("[data-go]");
    var srcCache = null;
    var busy = false;

    function setOut(html) { out.innerHTML = html; }

    function loadSrc() {
      if (srcCache) return Promise.resolve(srcCache);
      return fetch("code/topo/topo_critical_path.c", { cache: "no-store" })
        .then(function (r) { if (!r.ok) throw new Error("源码读取失败 " + r.status); return r.text(); })
        .then(function (t) { srcCache = t; return t; });
    }

    function run() {
      if (busy) return;
      busy = true;
      goBtn.disabled = true;
      var t0 = Date.now();
      setOut('<span class="sys">› 正在上传源码并调用 gcc 13.2.0 编译…</span>');

      loadSrc().then(function (src) {
        return fetch("https://wandbox.org/api/compile.json", {
          method: "POST",
          headers: { "Content-Type": "application/json" },
          body: JSON.stringify({
            compiler: "gcc-13.2.0-c",
            code: src,
            stdin: ta.value,
            options: "warning",
            "compiler-option-raw": "-O2"
          })
        });
      }).then(function (r) {
        if (!r.ok) throw new Error("编译服务返回 " + r.status);
        return r.json();
      }).then(function (d) {
        var ms = ((Date.now() - t0) / 1000).toFixed(1);
        var html = '<span class="sys">$ gcc -O2 topo_critical_path.c -o topo  ·  ' + ms + " s  ·  stdin " +
          esc(JSON.stringify(ta.value)) + "</span>\n";
        if (d.compiler_error) {
          html += '<span class="err">[编译错误]\n' + esc(d.compiler_error) + "</span>\n";
        }
        if (d.compiler_message) html += '<span class="sys">' + esc(d.compiler_message) + "</span>\n";
        if (d.status === "0") {
          html += '<span class="ok">[编译成功 · 程序开始运行]</span>\n\n';
          html += ansiToHTML(d.program_output || "");
          if (d.program_error) html += "\n" + ansiToHTML(d.program_error);
          html += '\n\n<span class="sys">[程序正常退出，退出码 0]</span>';
        } else {
          html += '<span class="err">[编译失败，退出码 ' + esc(d.status) + "]</span>";
          if (d.program_output) html += "\n" + ansiToHTML(d.program_output);
        }
        setOut(html);
        out.scrollTop = 0;
      }).catch(function (err) {
        setOut('<span class="err">× ' + esc(err.message || err) + "</span>\n" +
          '<span class="sys">如果一直失败，可能是网络无法访问 wandbox.org；源码仍可直接查看，本地编译命令见上方。</span>');
      }).then(function () {
        busy = false;
        goBtn.disabled = false;
      });
    }

    body.addEventListener("click", function (e) {
      var t = e.target;
      if (t.hasAttribute("data-go")) { run(); return; }
      if (t.hasAttribute("data-mi")) {
        var mi = t.getAttribute("data-mi");
        if (mi === "4") ta.value = "4\n2\n\n0"; else if (mi === "6") ta.value = "6\n\n0"; else ta.value = mi + "\n\n0";
        run();
      }
    });
  }

  /* ======================= 03 书籍借阅管理（AVL） ======================= */

  function initBst(body) {
    var seed = [
      { k: 50, n: "算法导论" }, { k: 30, n: "数据结构与算法分析" }, { k: 70, n: "C 程序设计语言" },
      { k: 20, n: "计算机组成原理" }, { k: 40, n: "操作系统概念" },
      { k: 60, n: "计算机网络：自顶向下" }, { k: 80, n: "数据库系统概念" }
    ];

    var st = { root: null, books: {}, sel: null, rot: 0, maxKey: 0, log: [] };

    function bh(n) { return n ? n.h : 0; }
    function fix(n) {
      n.h = 1 + Math.max(bh(n.l), bh(n.r));
      n.bf = bh(n.l) - bh(n.r);
      return n;
    }
    function rotR(y) {
      var x = y.l;
      y.l = x.r; x.r = y;
      fix(y); fix(x);
      return x;
    }
    function rotL(x) {
      var y = x.r;
      x.r = y.l; y.l = x;
      fix(x); fix(y);
      return y;
    }

    function insert(n, key, name, lg) {
      if (!n) { lg.push("插入 " + key + "「" + name + "」"); return { k: key, n: name, l: null, r: null, h: 1, bf: 0 }; }
      if (key < n.k) n.l = insert(n.l, key, name, lg);
      else if (key > n.k) n.r = insert(n.r, key, name, lg);
      else { lg.push("书号 " + key + " 已存在，不重复插入"); return n; }
      fix(n);
      if (n.bf > 1 && key < n.l.k) { lg.push("平衡因子 " + n.bf + " → 右旋 " + n.k); st.rot++; return rotR(n); }
      if (n.bf < -1 && key > n.r.k) { lg.push("平衡因子 " + n.bf + " → 左旋 " + n.k); st.rot++; return rotL(n); }
      if (n.bf > 1 && key > n.l.k) { lg.push("LR 双旋：" + n.k); st.rot++; n.l = rotL(n.l); return rotR(n); }
      if (n.bf < -1 && key < n.r.k) { lg.push("RL 双旋：" + n.k); st.rot++; n.r = rotR(n.r); return rotL(n); }
      return n;
    }

    function minNode(n) { while (n.l) n = n.l; return n; }

    function remove(n, key, lg) {
      if (!n) { lg.push("书号 " + key + " 不存在"); return null; }
      if (key < n.k) n.l = remove(n.l, key, lg);
      else if (key > n.k) n.r = remove(n.r, key, lg);
      else {
        lg.push("删除 " + key + "「" + n.n + "」");
        if (!n.l || !n.r) return n.l || n.r;
        var m = minNode(n.r);
        n.k = m.k; n.n = m.n;
        n.r = remove(n.r, m.k, lg);
      }
      fix(n);
      if (n.bf > 1 && n.l.bf >= 0) { lg.push("删除后失衡 → 右旋 " + n.k); st.rot++; return rotR(n); }
      if (n.bf > 1 && n.l.bf < 0) { st.rot++; lg.push("删除后 LR 双旋 " + n.k); n.l = rotL(n.l); return rotR(n); }
      if (n.bf < -1 && n.r.bf <= 0) { lg.push("删除后失衡 → 左旋 " + n.k); st.rot++; return rotL(n); }
      if (n.bf < -1 && n.r.bf > 0) { st.rot++; lg.push("删除后 RL 双旋 " + n.k); n.r = rotR(n.r); return rotL(n); }
      return n;
    }

    function find(n, key) {
      if (!n) return null;
      if (key === n.k) return n;
      return key < n.k ? find(n.l, key) : find(n.r, key);
    }

    body.innerHTML =
      '<p class="run-note">用浏览器内的同一套 AVL 算法做交互演示：新增、删除会实时改变树形并提示旋转；借出 / 归还只改业务状态，不动树结构。</p>' +
      '<div class="app">' +
        '<div class="app-bar"><span class="t">书籍借阅管理系统</span><span class="sp"></span>' +
          "<span data-statinfo>节点 0 · 高度 0 · 旋转 0</span>" +
          '<button type="button" class="btn" data-theme>浅色主题</button></div>' +
        '<div class="app-body bst-body">' +
          '<div class="app-main">' +
            '<div class="row-tools">' +
              '<input class="field" data-book placeholder="新书名" style="flex:1;min-width:90px">' +
              '<button type="button" class="btn pri" data-add>＋ 入库</button>' +
              '<button type="button" class="btn" data-del>删除</button>' +
              '<button type="button" class="btn" data-borrow>借出 / 归还</button>' +
            "</div>" +
            '<div class="book-list" data-books></div>' +
            '<div class="tree-log" data-log></div>' +
          "</div>" +
          '<div class="app-side">' +
            '<div class="tree-wrap" data-tree></div>' +
            '<p style="margin:7px 0 0;font-size:10.5px;color:var(--dim2);font-family:var(--mono)">中序编号 = 树中位置，绿圈为搜索命中</p>' +
          "</div>" +
        "</div>" +
      "</div>";

    var app = body.querySelector(".app");
    var booksEl = body.querySelector("[data-books]");
    var treeEl = body.querySelector("[data-tree]");
    var logEl = body.querySelector("[data-log]");
    var statEl = body.querySelector("[data-statinfo]");

    seed.forEach(function (b) {
      st.books[b.k] = { n: b.n, out: false };
      st.maxKey = Math.max(st.maxKey, b.k);
      st.root = insert(st.root, b.k, b.n, []);
    });

    function nodes() {
      var arr = [];
      (function walk(n, d) {
        if (!n) return;
        walk(n.l, d + 1);
        arr.push({ node: n, d: d });
        walk(n.r, d + 1);
      })(st.root, 0);
      return arr;
    }

    function draw() {
      var arr = nodes();
      if (!arr.length) {
        treeEl.innerHTML = '<div style="padding:40px;text-align:center;color:var(--dim2);font-size:12px">空树，先入库一本书</div>';
        statEl.textContent = "节点 0 · 高度 0 · 旋转 " + st.rot;
        return;
      }
      var gap = 46, rowH = 52;
      var maxD = 0;
      arr.forEach(function (o, i) {
        o.node.__x = i * gap + gap / 2;
        o.node.__y = o.d * rowH + 26;
        if (o.d > maxD) maxD = o.d;
      });
      var w = arr.length * gap, h = (maxD + 1) * rowH + 12;
      var svg = ['<svg viewBox="0 0 ' + w + " " + h + '" preserveAspectRatio="xMidYMin meet" style="min-height:' + h + 'px">'];
      (function lines(n) {
        if (!n) return;
        [[n.l], [n.r]].forEach(function (c) {
          var ch = c[0];
          if (ch) {
            svg.push('<line class="tree-line" x1="' + n.__x + '" y1="' + n.__y + '" x2="' + ch.__x + '" y2="' + ch.__y + '"></line>');
            lines(ch);
          }
        });
      })(st.root);
      var q = (body.querySelector("[data-book]").value || "").trim().toLowerCase();
      arr.forEach(function (o) {
        var n = o.node;
        var hit = q && (st.books[n.k] && st.books[n.k].n.toLowerCase().indexOf(q) >= 0);
        svg.push('<g class="tree-node' + (hit ? " hit" : "") + '"><circle cx="' + n.__x + '" cy="' + n.__y + '" r="16"></circle>' +
          '<text x="' + n.__x + '" y="' + n.__y + '">' + n.k + "</text></g>");
      });
      svg.push("</svg>");
      treeEl.innerHTML = svg.join("");
      treeEl.scrollLeft = Math.max(0, (st.root ? st.root.__x : 0) - treeEl.clientWidth / 2);
      var hh = (function hh(n) { return n ? n.h : 0; })(st.root);
      statEl.textContent = "节点 " + arr.length + " · 高度 " + hh + " · 旋转 " + st.rot;
    }

    function renderBooks() {
      var keys = Object.keys(st.books).map(Number).sort(function (a, b) { return a - b; });
      booksEl.innerHTML = keys.length ? keys.map(function (k) {
        var b = st.books[k];
        return '<div class="book' + (st.sel === k ? " sel" : "") + '" data-k="' + k + '">' +
          '<span class="k">' + k + "</span>" +
          '<span class="nm">' + esc(b.n) + "</span>" +
          '<span class="st ' + (b.out ? "out" : "in") + '">' + (b.out ? "借出" : "在架") + "</span></div>";
      }).join("") : '<div style="padding:22px;text-align:center;color:var(--dim2);font-size:12px">书库为空</div>';
    }

    function log(text) {
      st.log.unshift(text);
      st.log = st.log.slice(0, 4);
      logEl.innerHTML = st.log.map(function (s) { return "› " + s; }).join("<br>");
    }

    function refresh() { renderBooks(); draw(); }

    body.addEventListener("click", function (e) {
      var t = e.target;
      if (t.hasAttribute("data-theme")) {
        app.classList.toggle("light");
        t.textContent = app.classList.contains("light") ? "深色主题" : "浅色主题";
        return;
      }
      var row = t.closest ? t.closest(".book") : null;
      if (row) {
        st.sel = +row.getAttribute("data-k");
        refresh();
        return;
      }
      if (t.hasAttribute("data-add")) {
        var box = body.querySelector("[data-book]");
        var name = box.value.trim();
        if (!name) { box.focus(); return; }
        var lg = [];
        st.maxKey += 10;
        st.books[st.maxKey] = { n: name, out: false };
        st.root = insert(st.root, st.maxKey, name, lg);
        box.value = "";
        st.sel = st.maxKey;
        log(lg.join(" → "));
        refresh();
        return;
      }
      if (t.hasAttribute("data-del")) {
        if (st.sel == null) { log("先在左侧选一本书"); return; }
        var lg2 = [];
        st.root = remove(st.root, st.sel, lg2);
        delete st.books[st.sel];
        log(lg2.join(" → "));
        st.sel = null;
        refresh();
        return;
      }
      if (t.hasAttribute("data-borrow")) {
        if (st.sel == null) { log("先在左侧选一本书"); return; }
        st.books[st.sel].out = !st.books[st.sel].out;
        log("书号 " + st.sel + " 已" + (st.books[st.sel].out ? "借出（树结构不变）" : "归还入库"));
        refresh();
        return;
      }
    });

    body.addEventListener("input", function (e) {
      if (e.target.hasAttribute("data-book")) draw();
    });

    refresh();
    log("AVL 已按书号建树，插入 / 删除会自动平衡");
  }

  /* ======================= 挂载 ======================= */

  var INIT = { todo: initTodo, topo: initTopo, bst: initBst };

  function mount(runner) {
    var id = runner.getAttribute("data-run");
    var bodyEl = runner.querySelector(".run-body");
    if (runner.classList.contains("open")) { runner.classList.remove("open"); return; }
    if (!bodyEl.getAttribute("data-ready")) {
      try {
        INIT[id](bodyEl);
        bodyEl.setAttribute("data-ready", "1");
      } catch (err) {
        bodyEl.innerHTML = '<p class="run-note">演示初始化失败：' + esc(err.message) + "</p>";
      }
    }
    runner.classList.add("open");
  }

  function bind() {
    Array.prototype.forEach.call(document.querySelectorAll(".runner"), function (r) {
      var btn = r.querySelector(".run-toggle");
      if (btn) btn.addEventListener("click", function () { mount(r); });
    });
  }

  if (document.readyState === "loading") document.addEventListener("DOMContentLoaded", bind);
  else bind();
})();
