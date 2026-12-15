/* 站点通用交互：导航高亮 / 进场动画 / 复制命令 / 年份 */
(function () {
  'use strict';

  // ---- 导航高亮 ----
  var path = location.pathname.split('/').pop() || 'index.html';
  var scope = path.indexOf('projects/') > -1 || document.body.dataset.section === 'projects' ? 'projects' : 'home';
  document.querySelectorAll('[data-nav]').forEach(function (a) {
    if (a.dataset.nav === scope) a.classList.add('is-active');
  });

  // ---- 进场动画 ----
  var items = document.querySelectorAll('.reveal');
  if ('IntersectionObserver' in window && items.length) {
    // 锚点直达时，已经在视口上方的内容不会再触发观察，先直接点亮
    items.forEach(function (el) {
      var rect = el.getBoundingClientRect();
      if (rect.top < window.innerHeight * 0.95) el.classList.add('is-in');
    });
    var io = new IntersectionObserver(function (entries) {
      entries.forEach(function (entry) {
        if (entry.isIntersecting) {
          entry.target.classList.add('is-in');
          io.unobserve(entry.target);
        }
      });
    }, { rootMargin: '0px 0px -8% 0px', threshold: 0.05 });
    items.forEach(function (el) {
      if (!el.classList.contains('is-in')) io.observe(el);
    });
    // 兜底：任何异常情况下都不让内容一直不可见
    setTimeout(function () {
      items.forEach(function (el) { el.classList.add('is-in'); });
    }, 4000);
  } else {
    items.forEach(function (el) { el.classList.add('is-in'); });
  }

  // ---- 复制命令 ----
  document.querySelectorAll('[data-copy]').forEach(function (btn) {
    btn.addEventListener('click', function () {
      var text = btn.getAttribute('data-copy');
      var done = function () {
        var old = btn.textContent;
        btn.textContent = '已复制';
        setTimeout(function () { btn.textContent = old; }, 1600);
      };
      if (navigator.clipboard && navigator.clipboard.writeText) {
        navigator.clipboard.writeText(text).then(done, function () { fallback(text, done); });
      } else {
        fallback(text, done);
      }
    });
  });

  function fallback(text, cb) {
    var ta = document.createElement('textarea');
    ta.value = text;
    ta.style.position = 'fixed';
    ta.style.opacity = '0';
    document.body.appendChild(ta);
    ta.select();
    try { document.execCommand('copy'); cb(); } catch (e) { /* 忽略 */ }
    document.body.removeChild(ta);
  }

  // ---- 年份 ----
  document.querySelectorAll('[data-year]').forEach(function (el) {
    el.textContent = new Date().getFullYear();
  });
})();
