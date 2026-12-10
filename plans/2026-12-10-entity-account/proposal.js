function capturePath(id, device, theme) {
  return `captures/${device}-${theme}/${id}.png`;
}

function prototypePath(id, device = "desktop", theme = "light") {
  return `mockup.html?${new URLSearchParams({ screen: id, device, theme })}`;
}

function anchor(href, label) {
  const link = document.createElement("a");
  link.href = href;
  link.textContent = label;
  return link;
}

const preview = document.querySelector("#preview");
for (const [id, device, theme, label] of [
  ["sign-in", "phone", "light", "Server sign-in · Phone light"],
  ["need-key", "desktop", "dark", "New device · Desktop dark"],
  ["account", "desktop", "light", "Account settings · Desktop light"],
  ["export", "phone", "dark", "Private-key save picker · Phone dark"]
]) {
  const card = anchor(prototypePath(id, device, theme), "");
  const image = document.createElement("img");
  image.src = capturePath(id, device, theme);
  image.alt = "";
  image.width = device === "phone" ? 390 : 1240;
  image.height = device === "phone" ? 780 : 760;
  const title = document.createElement("span");
  title.textContent = label;
  card.append(image, title);
  preview.append(card);
}

const list = document.querySelector("#screen-list");
for (const [id, label] of screens) {
  const row = document.createElement("article");
  const heading = document.createElement("h3");
  const links = document.createElement("div");
  links.className = "screen-links";
  heading.textContent = label;
  for (const [device, theme] of variants) {
    const capture = anchor(capturePath(id, device, theme), `${device} ${theme}`);
    capture.setAttribute("aria-label", `${label}, ${device} ${theme} PNG`);
    links.append(capture);
  }
  const demo = anchor(prototypePath(id), "Prototype →");
  demo.setAttribute("aria-label", `${label} prototype`);
  demo.className = "demo";
  row.append(heading, links, demo);
  list.append(row);
}
