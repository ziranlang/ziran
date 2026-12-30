document.body.style.margin = "8px";
document.body.innerHTML =
  '<div id=r style="width:100px;height:80px;overflow:auto;border:3px solid"><div style="height:200px"></div><div id=t style="width:40px;height:20px;padding:3px;box-sizing:border-box"></div><div style="height:200px"></div></div>';
const r = document.getElementById("r"),
  t = document.getElementById("t");
const wait = (ms) => new Promise((f) => setTimeout(f, ms));
const f = (b) => b && [b.x, b.y, b.width, b.height].join();
const o = new IntersectionObserver(
  (es, ob) => {
    for (const e of es)
      print(
        "io",
        e.isIntersecting,
        e.intersectionRatio.toFixed(2),
        f(e.boundingClientRect),
        f(e.intersectionRect),
        f(e.rootBounds),
        ob === o
      );
  },
  { root: r, threshold: [0, 0.5, 1] }
);
o.observe(t);
await wait(150);
r.scrollTop = 130;
await wait(150);
r.scrollTop = 150;
await wait(150);
r.scrollTop = 0;
await wait(150);
o.disconnect();
const s = new ResizeObserver((es) => {
  for (const e of es)
    print(
      "ro",
      f(e.contentRect),
      e.borderBoxSize[0].inlineSize,
      e.borderBoxSize[0].blockSize,
      e.contentBoxSize[0].inlineSize
    );
});
s.observe(t);
await wait(100);
t.style.width = "70px";
await wait(100);
t.style.color = "red";
await wait(100);
t.style.display = "none";
await wait(100);
t.style.display = "";
await wait(100);
s.unobserve(t);
t.style.width = "10px";
await wait(100);
const v = new IntersectionObserver((es) => {
  for (const e of es) print("vp", e.isIntersecting, e.intersectionRatio);
});
v.observe(r);
const d = document.createElement("div");
v.observe(d);
await wait(100);
r.style.marginTop = "3000px";
await wait(100);
r.remove();
await wait(100);
print("end");
