import { print } from "ziran";

export async function main() {
  const frame = document.createElement("iframe");
  frame.width = "240";
  frame.height = "120";
  document.body.append(frame);
  const next = () => new Promise((resolve) => requestAnimationFrame(() => resolve()));
  await next();
  await next();
  const w = frame.contentWindow;
  const q = w.matchMedia("(min-width: 300px)");
  const log = [];
  const legacy = (e) => log.push("legacy " + e.matches);
  q.addListener(legacy);
  q.onchange = (e) =>
    log.push([e.type, e.matches, e.media, e.target === q, e.isTrusted].join(" "));
  q.addEventListener("change", () => log.push("once"), { once: true });
  const tall = w.matchMedia("(min-height: 140px)");
  tall.addListener(legacy);
  w.addEventListener("resize", (e) =>
    log.push(
      [e.type, w.innerWidth, w.innerHeight, e.target === w, e.view === w].join(" ")
    )
  );
  print([q.matches, w.innerWidth, w.innerHeight].join(" "));
  frame.width = "290";
  frame.width = "340";
  await next();
  await next();
  print(log.join("|"));
  log.length = 0;
  q.removeListener(legacy);
  frame.height = "150";
  await next();
  await next();
  print(log.join("|"));
  log.length = 0;
  frame.width = "280";
  await next();
  await next();
  print(log.join("|"));
  log.length = 0;
  q.onchange = null;
  tall.removeListener(legacy);
  w.onresize = () => log.push("window");
  frame.width = "350";
  frame.height = "100";
  await next();
  await next();
  print(log.join("|"));
  const owner = document;
  w.onresize = (e) => {
    print(
      ["resize", document === owner, e instanceof w.Event, e.target === w].join(" ")
    );
    navigation.navigate("#resized");
  };
  q.onchange = (e) => {
    print(
      [
        "change",
        document === owner,
        e instanceof w.MediaQueryListEvent,
        e.target === q
      ].join(" ")
    );
    navigation.navigate("#narrow");
  };
  frame.height = "130";
  await next();
  await next();
  print([location.hash, w.location.hash === ""].join(" "));
  w.onresize = null;
  frame.width = "250";
  await next();
  await next();
  print([location.hash, w.location.hash === ""].join(" "));
  frame.remove();
}
