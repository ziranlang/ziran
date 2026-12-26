(function () {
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
const guideSearch = document.getElementById("guide-search");
if (guideSearch) {
  const guides = [...document.querySelectorAll("#guide .link-list a")];
  guideSearch.hidden = false;
  guideSearch.addEventListener("input", () => {
    const query = guideSearch.value.trim().toLowerCase();
    for (const guide of guides) {
      guide.hidden = !guide.textContent.toLowerCase().includes(query);
    }
    const count = guides.filter((guide) => !guide.hidden).length;
    guideSearch.nextElementSibling.textContent = query
      ? `${count} matching ${count === 1 ? "guide" : "guides"}`
      : "";
  });
}
