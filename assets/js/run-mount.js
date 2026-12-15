(function () {
  "use strict";

  var META = {
    todo: ["运行系统", "交互演示 · 可增删改查"],
    topo: ["在线编译运行", "真 gcc 编译 · 真实输出"],
    bst: ["运行系统", "交互演示 · AVL 树可视化"]
  };

  Array.prototype.forEach.call(document.querySelectorAll(".item"), function (item) {
    var build = item.querySelector(".build");
    if (!build || item.querySelector(".runner")) return;

    var id = item.getAttribute("data-id");
    var meta = META[id] || ["运行系统", "交互演示"];

    var box = document.createElement("div");
    box.className = "runner";
    box.setAttribute("data-run", id);
    box.innerHTML =
      '<button type="button" class="run-toggle">' +
        '<span class="run-ico">▶</span>' +
        '<span class="run-label">' + meta[0] + "</span>" +
        '<span class="run-tag">' + meta[1] + "</span>" +
        '<span class="chev" aria-hidden="true"></span>' +
      "</button>" +
      '<div class="run-body"></div>';

    build.parentNode.insertBefore(box, build);
  });
})();
