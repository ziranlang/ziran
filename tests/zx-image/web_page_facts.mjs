const error = (action) => {
  try {
    return String(action());
  } catch (problem) {
    return `${problem.name}`;
  }
};
const place = (element) => {
  const { x, y, width, height } = element.getBoundingClientRect();
  return [x, y, width, height].map(Math.round).join();
};
const picture = `data:image/svg+xml,${encodeURIComponent(
  '<svg xmlns="http://www.w3.org/2000/svg" width="150" height="90"><rect width="150" height="90" fill="blue"/></svg>'
)}`;

// A shadow tree takes the place of the contents of its host.
document.body.style.width = "500px";
const host = document.createElement("div");
host.innerHTML =
  '<u style="width:50px">a</u><u style="width:60px">b</u><s slot=none>gone</s>';
host.style.cssText = "font-size:30px;color:rgb(1, 2, 3)";
document.body.append(host);
const shadow = host.attachShadow({ mode: "open" });
shadow.innerHTML =
  '<div style="display:flex;height:20px"><slot></slot><b style="width:9px"></b></div>';
print(
  place(host),
  place(host.children[0]),
  place(host.children[1]),
  place(host.children[2])
);
const last = shadow.querySelector("b");
print(place(last), getComputedStyle(last).color, getComputedStyle(last).fontSize);
print(
  document.elementFromPoint(120, 10) === host,
  shadow.elementFromPoint(120, 10) === last
);

// A picture has its own size, and keeps its shape.
const image = document.createElement("img");
image.src = picture;
await new Promise((resolve) => {
  image.onload = resolve;
  document.body.append(image);
});
print(image.getBoundingClientRect().width, image.getBoundingClientRect().height);
image.width = 50;
print(image.getBoundingClientRect().height);

// The largest thing that the page shows.
const entry = await new Promise((resolve) => {
  new PerformanceObserver((list) => {
    const found = list.getEntries().find((item) => item.element === image);
    if (found) {
      resolve(found);
    }
  }).observe({ type: "largest-contentful-paint" });
  host.remove();
  image.width = 400;
  document.body.append("x");
});
print(entry.size, picture.startsWith(entry.url), entry.toJSON().url === entry.url);

// Zoom counts at once, also for what is inside.
const outer = document.createElement("div");
const inner = document.createElement("i");
outer.append(inner);
document.body.append(outer);
outer.style.zoom = "2";
print(outer.currentCSSZoom, inner.currentCSSZoom);

// Relations by reference.
outer.ariaLabelledByElements = [inner];
print(
  outer.ariaLabelledByElements[0] === inner,
  outer.getAttribute("aria-labelledby") === ""
);

// Style sheets that import others, and registered properties.
const style = document.createElement("style");
style.textContent = '@import url("data:text/css,p{color:rgb(4,5,6)}");';
await new Promise((resolve) => {
  style.onload = resolve;
  document.head.append(style);
});
const text = document.body.appendChild(document.createElement("p"));
print(getComputedStyle(text).color, style.sheet.cssRules[0].styleSheet.cssRules.length);
CSS.registerProperty({
  name: "--gap",
  syntax: "<length>",
  inherits: false,
  initialValue: "3px"
});
text.style.setProperty("--gap", "red");
print(getComputedStyle(text).getPropertyValue("--gap"));
print(
  error(() => CSS.registerProperty({ name: "--gap", syntax: "*", inherits: true }))
);

// A canvas writes other formats, and pictures come from files.
const canvas = document.createElement("canvas");
canvas.width = 20;
canvas.height = 10;
canvas.getContext("2d").fillRect(0, 0, 20, 10);
for (const type of ["image/png", "image/jpeg", "image/webp"]) {
  const file = await new Promise((resolve) => canvas.toBlob(resolve, type));
  const bitmap = await createImageBitmap(file);
  print(file.type, bitmap.width, bitmap.height);
}

// An element has the method only when it can hold a document.
print(error(() => HTMLIFrameElement.prototype.getSVGDocument.call(canvas)));
print("getSVGDocument" in canvas, "getSVGDocument" in document.createElement("embed"));
print(performance.eventCounts.size > 20, performance.eventCounts.has("click"));
