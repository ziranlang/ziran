// Code that never asks needs its page and gets it, also without a window.
document.title = "used";
console.log(document.title, window === self);
