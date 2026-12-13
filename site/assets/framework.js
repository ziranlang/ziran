"use strict";

previewTools(document.querySelector(".preview"), (doc) => {
  if (doc.documentElement.id === "love") {
    doc.querySelector("canvas").style.margin = "auto";
  }
});
