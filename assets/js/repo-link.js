/* ===== 项目仓库修正：待办任务管理器有独立仓库，源码跳转走那个仓库 =====
 *  aurora.js 默认把所有项目链接到简历仓库的 code/ 目录，
 *  这里只覆盖有独立仓库的项目，未列出的项目保持原样。
 */
(function () {
  "use strict";

  var OWN = {
    todo: "https://github.com/Eternity-gu/simple-todo-manager"
  };

  /* 卡片上的「源码目录 / 项目仓库」按钮 */
  function fixChip() {
    for (var id in OWN) {
      if (!Object.prototype.hasOwnProperty.call(OWN, id)) continue;
      var a = document.querySelector('.item[data-id="' + id + '"] .chip-gh a');
      if (!a) continue;
      a.href = OWN[id];
      a.textContent = "项目仓库 " + OWN[id].split("/").pop() + " ↗";
      a.title = OWN[id];
    }
  }

  /* 源码读取失败时才出现的「GitHub 原文」链接，同样指到独立仓库的同名文件 */
  function fixTip(tip) {
    var item = tip.closest ? tip.closest(".item") : null;
    if (!item) return;
    var id = item.getAttribute("data-id");
    if (!OWN[id]) return;
    var tab = item.querySelector(".vtab.is-active");
    var name = tab ? tab.textContent.trim() : "";
    if (!name) return;
    var a = tip.querySelector('a[target="_blank"]');
    if (a) a.href = OWN[id] + "/blob/main/" + name;
  }

  fixChip();

  /* aurora.js 只在读取失败时插入 .code-tip，靠监听补齐 */
  if (window.MutationObserver) {
    new MutationObserver(function () {
      var tips = document.querySelectorAll(".code-tip");
      for (var i = 0; i < tips.length; i++) fixTip(tips[i]);
    }).observe(document.body, { childList: true, subtree: true });
  }
})();
