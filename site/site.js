(function () {
  var exampleTabs = document.querySelector(".example-tabs");
  if (exampleTabs) {
    var tabs = Array.from(exampleTabs.querySelectorAll('[role="tab"]'));
    var exampleLink = document.querySelector(".example-link");
    var sourceTag = document.querySelector(".hero-code .code-tag");
    var exampleLinks = {
      "example-sum": "examples.html#console",
      "example-counter": "examples.html#ui",
      "example-greet": "examples.html#console"
    };
    function selectExample(tab) {
      tabs.forEach(function (item) {
        var selected = item === tab;
        item.setAttribute("aria-selected", String(selected));
        item.tabIndex = selected ? 0 : -1;
        document.getElementById(item.getAttribute("aria-controls")).hidden = !selected;
      });
      var id = tab.getAttribute("aria-controls");
      var panel = document.getElementById(id);
      if (sourceTag) {
        sourceTag.textContent = "." + (panel.dataset.sourceExtension || "ts");
      }
      if (exampleLink) {
        exampleLink.href = exampleLinks[id];
      }
      exampleTabs.dispatchEvent(new Event("examplechange"));
    }
    tabs.forEach(function (tab, index) {
      tab.addEventListener("click", function () {
        selectExample(tab);
      });
      tab.addEventListener("keydown", function (event) {
        var next;
        if (event.key === "ArrowRight") {
          next = (index + 1) % tabs.length;
        } else if (event.key === "ArrowLeft") {
          next = (index + tabs.length - 1) % tabs.length;
        } else if (event.key === "Home") {
          next = 0;
        } else if (event.key === "End") {
          next = tabs.length - 1;
        } else {
          return;
        }
        event.preventDefault();
        selectExample(tabs[next]);
        tabs[next].focus();
      });
    });
    exampleTabs.hidden = false;
  }
  var dialog = document.querySelector(".support-dialog");
  if (dialog && dialog.showModal) {
    var dialogTitle = dialog.querySelector("h3");
    var dialogQr = dialog.querySelector(".support-qr");
    var dialogAddress = dialog.querySelector(".support-full");
    var copyButton = dialog.querySelector(".support-copy");
    var copyStatus = dialog.querySelector(".support-status");
    document.querySelectorAll(".support-address").forEach(function (button) {
      button.addEventListener("click", function () {
        dialogTitle.textContent = button.dataset.coin;
        dialogQr.src = button.dataset.qr;
        dialogQr.alt = "QR code for the " + button.dataset.coin + " address";
        dialogAddress.textContent = button.dataset.address;
        copyButton.textContent = "Copy address";
        copyStatus.textContent = "";
        dialog.showModal();
        dialog.focus();
      });
    });
    copyButton.addEventListener("click", function () {
      var address = dialogAddress.textContent;
      function fallback() {
        var range = document.createRange();
        range.selectNodeContents(dialogAddress);
        var selection = window.getSelection();
        selection.removeAllRanges();
        selection.addRange(range);
        copyStatus.textContent = "Address selected. Press Ctrl+C to copy it.";
      }
      if (!navigator.clipboard) {
        fallback();
        return;
      }
      navigator.clipboard.writeText(address).then(function () {
        copyButton.textContent = "Copied";
        copyStatus.textContent = "Address copied.";
      }, fallback);
    });
    dialog.querySelector(".support-close").addEventListener("click", function () {
      dialog.close();
    });
    dialog.addEventListener("click", function (event) {
      if (event.target === dialog) {
        dialog.close();
      }
    });
  }
  document.querySelectorAll(".article-body pre").forEach(function (block) {
    var button = document.createElement("button");
    button.type = "button";
    button.className = "copy-button";
    button.textContent = "Copy";
    button.setAttribute("aria-label", "Copy code");
    button.addEventListener("click", function () {
      if (!navigator.clipboard) {
        return;
      }
      navigator.clipboard
        .writeText(block.querySelector("code").textContent)
        .then(function () {
          button.textContent = "Copied";
          setTimeout(function () {
            button.textContent = "Copy";
          }, 1800);
        });
    });
    block.appendChild(button);
  });
})();
