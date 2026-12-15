/* C 源代码查看器：读取仓库内的源文件，做轻量语法着色，附行号 / 复制 / 下载 / GitHub 链接 */
(function () {
  'use strict';

  var cfg = window.CODEVIEW_CONFIG;
  if (!cfg || !cfg.files || !cfg.files.length) return;

  var GH = 'https://github.com/Eternity-gu/resume/blob/main/';
  var tabsEl = document.getElementById('tabs');
  var gutterEl = document.getElementById('gutter');
  var codeEl = document.getElementById('code');
  var locEl = document.getElementById('loc');
  var copyBtn = document.getElementById('copy-code');
  var dlEl = document.getElementById('download');
  var ghEl = document.getElementById('github-file');

  // 关键字 / 类型 / 宏 的着色规则
  var RE = new RegExp([
    '(\\/\\*[\\s\\S]*?\\*\\/|\\/\\/[^\\n]*)',                                  // 1 注释
    '("(?:\\\\.|[^"\\\\\\n])*")',                                              // 2 字符串
    "('(?:\\\\.|[^'\\\\\\n])*')",                                              // 3 字符
    '(^[ \\t]*#[^\\n]*)',                                                      // 4 预处理
    '(\\b(?:int|char|void|float|double|long|short|unsigned|signed|size_t|ssize_t|wchar_t|FILE|bool|' +
      'HWND|HDC|HBRUSH|HPEN|HFONT|HBITMAP|HINSTANCE|HICON|HCURSOR|HMENU|RECT|POINT|SIZE|MSG|WPARAM|LPARAM|' +
      'LRESULT|UINT|BOOL|DWORD|WORD|BYTE|LPVOID|LPCWSTR|LPWSTR|HBRUSH|HGDIOBJ|COLORREF|TRACKMOUSEEVENT)\\b)', // 5 类型
    '(\\b(?:auto|break|case|const|continue|default|do|else|enum|extern|for|goto|if|inline|register|restrict|' +
      'return|sizeof|static|struct|switch|typedef|union|volatile|while)\\b)',  // 6 关键字
    '(\\b\\d+(?:\\.\\d+)?[uUlLfF]*\\b)',                                       // 7 数字
    '(\\b[A-Za-z_]\\w*(?=\\s*\\())',                                          // 8 函数调用
    '(\\b[A-Z][A-Z0-9_]{2,}\\b)'                                              // 9 宏 / 常量
  ].join('|'), 'gm');

  function esc(s) {
    return s.replace(/&/g, '&amp;').replace(/</g, '&lt;').replace(/>/g, '&gt;');
  }

  function highlight(src) {
    var out = '', last = 0, m;
    RE.lastIndex = 0;
    while ((m = RE.exec(src)) !== null) {
      if (m[0] === '') { RE.lastIndex++; continue; }
      out += esc(src.slice(last, m.index));
      var cls = m[1] ? 'com' : (m[2] || m[3]) ? 'str' : m[4] ? 'pre' : m[5] ? 'type'
        : m[6] ? 'key' : m[7] ? 'num' : m[8] ? 'fn' : 'mac';
      out += '<span class="tk-' + cls + '">' + esc(m[0]) + '</span>';
      last = m.index + m[0].length;
    }
    return out + esc(src.slice(last));
  }

  function sizeText(n) {
    return n < 1024 ? n + ' B' : (n / 1024).toFixed(n < 102400 ? 1 : 0) + ' KB';
  }

  function renderGutter(count) {
    var arr = new Array(count);
    for (var i = 0; i < count; i++) arr[i] = i + 1;
    gutterEl.textContent = arr.join('\n');
  }

  var cache = {};
  var current = null;

  function select(idx) {
    var file = cfg.files[idx];
    current = file;
    Array.prototype.forEach.call(tabsEl.children, function (t, i) {
      t.classList.toggle('is-active', i === idx);
    });
    if (ghEl) ghEl.href = GH + file.path.replace(/^\.\.\//, '').replace(/^\.\//, '');
    if (dlEl) dlEl.href = file.path;

    if (cache[file.path]) { paint(cache[file.path], file); return; }

    codeEl.textContent = '正在读取源代码…';
    gutterEl.textContent = '';
    if (locEl) locEl.textContent = '';

    fetch(file.path)
      .then(function (r) {
        if (!r.ok) throw new Error(r.status);
        return r.text();
      })
      .then(function (text) {
        cache[file.path] = text;
        paint(text, file);
      })
      .catch(function () {
        codeEl.innerHTML = '<span class="tk-com">/* 无法自动载入源码（可能是本地直接打开文件）。' +
          '请通过部署后的网址访问，或点击右上角 “GitHub” 查看。 */</span>';
      });
  }

  function paint(text, file) {
    text = text.replace(/\r\n/g, '\n');
    codeEl.innerHTML = highlight(text);
    var lines = text.split('\n');
    renderGutter(lines.length);
    if (locEl) locEl.textContent = lines.length.toLocaleString('en-US') + ' 行 · ' + sizeText(new Blob([text]).size);
    if (dlEl) dlEl.setAttribute('download', file.name);
    codeEl.parentElement.parentElement.scrollTop = 0;
  }

  cfg.files.forEach(function (f, i) {
    var b = document.createElement('button');
    b.type = 'button';
    b.className = 'tab';
    b.textContent = f.name;
    b.title = f.note || f.name;
    b.addEventListener('click', function () { select(i); });
    tabsEl.appendChild(b);
  });

  if (copyBtn) {
    copyBtn.addEventListener('click', function () {
      if (!current || !cache[current.path]) return;
      var text = cache[current.path];
      var done = function () {
        var old = copyBtn.textContent;
        copyBtn.textContent = '已复制';
        setTimeout(function () { copyBtn.textContent = old; }, 1600);
      };
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(done, function () {});
      }
    });
  }

  select(0);
})();
