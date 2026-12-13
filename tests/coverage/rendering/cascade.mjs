// This exact function runs in the native Ziran DOM and the reference browser.
// A more specific rule beats a later declaration. Removing the class must
// expose the control, and reapplying it must restore the original value.
export function observe(samples) {
  const target = document.createElement("div");
  target.setAttribute("style", "width:160px;height:80px;font-size:16px;color:#123456");
  const sheet = document.createElement("style");
  document.head.append(sheet);
  document.body.append(target);
  const output = [];
  for (const sample of samples) {
    const [name, positive, controlValue, read] = sample;
    sheet.textContent =
      `.picked{${name}:${positive}}` +
      (controlValue ? `div{${read}:${controlValue}}` : "");
    target.setAttribute("class", "picked");
    const first = getComputedStyle(target)[read];
    if (!controlValue) {
      output.push([first]);
      continue;
    }
    target.removeAttribute("class");
    const control = getComputedStyle(target)[read];
    target.setAttribute("class", "picked");
    const restored = getComputedStyle(target)[read];
    output.push([first, control, restored]);
  }
  target.remove();
  sheet.remove();
  return output;
}
