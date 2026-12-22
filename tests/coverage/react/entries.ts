import type { Probe } from "../components/run.ts";

// Every case runs one async function on both libraries and compares its text.
// Server cases use React's Node build; the others run both in a browser.
type Entry = Omit<Probe, "source" | "expected"> & { expected: string };

const host = `const host: any = document.createElement("div");
  document.body.appendChild(host);`;

const resourceHint = (name: string, call: string, expected: string): Entry => ({
  id: `resource-${name.toLowerCase()}`,
  feature: `react-dom.${name}`,
  entries: { "react-dom": [name] },
  run: `${call}
    ${call}
    return Array.from(document.head.querySelectorAll("link, script"))
      .filter((node: any) => node.tagName === "LINK" || node.hasAttribute("async"))
      .map((node: any) => [node.tagName, node.getAttribute("rel"),
        node.getAttribute("href") ?? node.getAttribute("src"), node.getAttribute("as"),
        node.getAttribute("type"), node.getAttribute("crossorigin")].join(" ").trim())
      .join("|");`,
  expected
});

const version = (entry: string, id: string, node = false): Entry => ({
  id: `version-${id}`,
  feature: entry === "react" ? "version" : `${entry}.version`,
  entries: { [entry]: ["version"] },
  node,
  run: "return version;",
  expected: "19.3.1"
});

const memoCache = (
  id: string,
  feature: string,
  entry: string,
  name: string
): Entry => ({
  id,
  feature,
  imports: ["createElement"],
  entries: {
    [entry]: [name],
    "react-dom/client": ["createRoot"],
    "react-dom": ["flushSync"]
  },
  run: `${host}
    const cache: any = ${name === "c" ? "c" : `(${name} as any).c`};
    const empty = Symbol.for("react.memo_cache_sentinel");
    let computed = 0;
    const View = component((props: any) => {
      const slots: any = cache(2);
      if (slots[0] !== props.value) {
        computed++;
        slots[1] = (slots[0] === empty ? "first " : "again ") + props.value;
        slots[0] = props.value;
      }
      return createElement("p", null, slots[1]);
    });
    const root: any = createRoot(host);
    const seen: string[] = [];
    for (const value of ["a", "a", "b"]) {
      flushSync(() => root.render(createElement(View, { value })));
      seen.push(host.textContent + computed);
    }
    return seen.join();`,
  expected: "first a1,first a1,again b2"
});

const classUpdate = (base: string): Entry[] => [
  {
    id: `${base.toLowerCase()}-set-state`,
    feature: `${base}.setState`,
    imports: [base, "createElement"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      let view: any;
      const calls: string[] = [];
      class Counter extends ${base} {
        state: any = { count: 1, name: "n" };
        componentDidMount() { view = this; }
        render() { return createElement("p", null, this.state.name + this.state.count); }
      }
      flushSync(() => (createRoot(host) as any).render(createElement(Counter, { step: 3 })));
      const seen = [host.textContent];
      flushSync(() => view.setState({ count: 5 }, () => calls.push("called")));
      seen.push(host.textContent);
      flushSync(() => {
        view.setState((state: any, props: any) => ({ count: state.count + props.step }));
        view.setState((state: any) => ({ count: state.count * 2 }));
      });
      seen.push(host.textContent);
      return seen.concat(calls).join();`,
    expected: "n1,n5,n16,called"
  },
  {
    id: `${base.toLowerCase()}-force-update`,
    feature: `${base}.forceUpdate`,
    imports: [base, "createElement"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      let view: any;
      let outside = 1;
      const calls: string[] = [];
      class Reader extends ${base} {
        componentDidMount() { view = this; }
        render() { return createElement("p", null, "v" + outside); }
      }
      flushSync(() => (createRoot(host) as any).render(createElement(Reader)));
      outside = 2;
      const before = host.textContent;
      flushSync(() => view.forceUpdate(() => calls.push("called")));
      return [before, host.textContent].concat(calls).join();`,
    expected: "v1,v2,called"
  }
];

const late = `let finish: any;
  const data: any = new Promise((resolve) => { finish = resolve; });
  const Late = component(() => createElement("b", null, use(data)));
  const app = () => createElement("main", null, "top",
    createElement(Suspense, { fallback: createElement("i", null, "wait") }, createElement(Late)));`;

const decode = `const read = async (stream: any) => {
    const reader = stream.getReader();
    let text = "";
    for (;;) {
      const part: any = await reader.read();
      if (part.done) return text;
      text += chars(part.value);
    }
  };
  const plain = (text: string) => text.replace(/<script[^]*?<\\/script>/g, "")
    .replace(/<link[^>]*>/g, "").replace(/<template id="[^"]*">/g, "<template>");`;

const streamed = ["createElement", "Suspense", "use"];

const entries: Entry[] = [
  {
    id: "children-count",
    feature: "Children.count",
    imports: ["createElement"],
    run: `return [Children.count([createElement("a"), null, "t", [1, 2], true]),
      Children.count(null), Children.count(undefined), Children.count("x")].join();`,
    expected: "6,0,0,1"
  },
  {
    id: "children-for-each",
    feature: "Children.forEach",
    imports: ["createElement"],
    run: `const seen: string[] = [];
      Children.forEach([createElement("a"), false, ["x", 2]], (child: any, i: number) => {
        seen.push(i + ":" + (child === null ? "null" : child.type ?? child));
      });
      Children.forEach(null, () => { seen.push("never"); });
      return seen.join();`,
    expected: "0:a,1:null,2:x,3:2"
  },
  {
    id: "children-map",
    feature: "Children.map",
    imports: ["createElement"],
    run: `const mapped: any = Children.map([createElement("a"), null, ["x"]],
        (child: any, i: number) => child === null ? null : [i, child.type ?? child]);
      return JSON.stringify(mapped) + String(Children.map(null, () => 1));`,
    expected: '[0,"a",2,"x"]null'
  },
  {
    id: "children-only",
    feature: "Children.only",
    imports: ["createElement"],
    run: `const node: any = createElement("a");
      const failures = [[node], "text", null].map((value: any) => {
        try { Children.only(value); return "ok"; } catch { return "throws"; }
      });
      return String(Children.only(node) === node) + failures.join("");`,
    expected: "truethrowsthrowsthrows"
  },
  {
    id: "children-to-array",
    feature: "Children.toArray",
    imports: ["createElement"],
    run: `const list: any = Children.toArray([createElement("a"), null, ["x", [false, 3]]]);
      return list.map((child: any) => child.type ?? child).join() +
        "/" + (Children.toArray(null) as any).length;`,
    expected: "a,x,3/0"
  },
  ...classUpdate("Component"),
  ...classUpdate("PureComponent"),
  {
    id: "pure-component-flag",
    feature: "PureComponent.isPureReactComponent",
    imports: ["Component", "PureComponent", "createElement"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      const seen: string[] = [];
      class Pure extends PureComponent {
        componentDidMount() { seen.push("pure " + String((this as any).isPureReactComponent)); }
        render() { return "p"; }
      }
      class Plain extends Component {
        componentDidMount() { seen.push("plain " + String((this as any).isPureReactComponent)); }
        render() { return "c"; }
      }
      flushSync(() => (createRoot(host) as any).render(
        [createElement(Pure, { key: "a" }), createElement(Plain, { key: "b" })]));
      return seen.join();`,
    expected: "pure true,plain undefined"
  },
  {
    id: "client-internals-dispatcher",
    feature: "__CLIENT_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE",
    imports: ["createElement"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      const shared: any = __CLIENT_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE;
      const seen = [Object.keys(shared).join(""), String(shared.H), String(shared.T)];
      const Reader = component(() => {
        const [value] = shared.H.useState("state");
        return createElement("p", null, value + typeof shared.H.useMemoCache);
      });
      flushSync(() => (createRoot(host) as any).render(createElement(Reader)));
      return seen.concat(host.textContent).join();`,
    expected: "HATS,null,null,statefunction"
  },
  memoCache(
    "compiler-runtime-export",
    "__COMPILER_RUNTIME",
    "react",
    "__COMPILER_RUNTIME"
  ),
  memoCache(
    "compiler-runtime-entry",
    "react/compiler-runtime.c",
    "react/compiler-runtime",
    "c"
  ),
  {
    id: "cache-refresh",
    feature: "unstable_useCacheRefresh",
    imports: ["createElement"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      const functions: any[] = [];
      const View = component((props: any) => {
        functions.push(unstable_useCacheRefresh());
        return createElement("p", null, props.value);
      });
      const root: any = createRoot(host);
      flushSync(() => root.render(createElement(View, { value: "a" })));
      flushSync(() => root.render(createElement(View, { value: "b" })));
      const result = functions[0]();
      await tick();
      return [host.textContent, functions.length, String(result),
        String(functions[0] === functions[1])].join();`,
    expected: "b,2,undefined,true"
  },
  version("react", "react"),
  version("react-dom", "dom"),
  version("react-dom/client", "client"),
  version("react-dom/server", "server", true),
  version("react-dom/static", "static", true),
  {
    id: "jsx-runtime-element",
    feature: "react/jsx-runtime.jsx",
    entries: {
      "react/jsx-runtime": ["jsx"],
      "react-dom/server": ["renderToStaticMarkup"]
    },
    run: `const node: any = jsx("p", { id: "a", children: "text" }, 7);
      return [node.type, node.key, node.props.children, "key" in node.props,
        renderToStaticMarkup(node)].join();`,
    expected: 'p,7,text,false,<p id="a">text</p>'
  },
  {
    id: "jsx-runtime-children",
    feature: "react/jsx-runtime.jsxs",
    entries: {
      "react/jsx-runtime": ["jsx", "jsxs"],
      "react-dom/server": ["renderToStaticMarkup"]
    },
    run: `const Label = component((props: any) => jsxs("b", { children: [props.text, "!"] }));
      return renderToStaticMarkup(jsxs("div", { children: ["a", jsx(Label, { text: "b" })] }));`,
    expected: "<div>a<b>b!</b></div>"
  },
  {
    id: "jsx-runtime-fragment",
    feature: "react/jsx-runtime.Fragment",
    entries: {
      "react/jsx-runtime": ["Fragment", "jsx", "jsxs"],
      "react-dom/server": ["renderToStaticMarkup"]
    },
    run: `return renderToStaticMarkup(jsxs(Fragment, {
        children: [jsx("i", { children: "a" }), "b"] }));`,
    expected: "<i>a</i>b"
  },
  {
    id: "jsx-dev-runtime-element",
    feature: "react/jsx-dev-runtime.jsxDEV",
    entries: {
      "react/jsx-dev-runtime": ["jsxDEV"],
      "react-dom/server": ["renderToStaticMarkup"]
    },
    development: true,
    run: `const node: any = jsxDEV("p", { children: "text" }, "k", false);
      return [node.type, node.key, renderToStaticMarkup(node)].join();`,
    expected: "p,k,<p>text</p>"
  },
  {
    id: "jsx-dev-runtime-fragment",
    feature: "react/jsx-dev-runtime.Fragment",
    entries: {
      "react/jsx-dev-runtime": ["Fragment", "jsxDEV"],
      "react-dom/server": ["renderToStaticMarkup"]
    },
    development: true,
    run: `return renderToStaticMarkup(jsxDEV(Fragment, { children: ["a", "b"] }, undefined, true));`,
    expected: "ab"
  },
  {
    id: "dom-internals",
    feature: "react-dom.__DOM_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE",
    entries: {
      "react-dom": ["__DOM_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE"],
      "react-dom/client": ["createRoot"]
    },
    run: `const shared: any = __DOM_INTERNALS_DO_NOT_USE_OR_WARN_USERS_THEY_CANNOT_UPGRADE;
      typeof createRoot;
      shared.d.C("https://a.example", "");
      shared.d.L("/b.png", "image", { fetchPriority: "high" });
      const links = Array.from(document.head.querySelectorAll("link")).map((node: any) =>
        [node.rel, node.getAttribute("href"), node.getAttribute("as"),
          node.getAttribute("crossorigin"), node.getAttribute("fetchpriority")].join(" "));
      return [Object.keys(shared.d).join(""), shared.p]
        .concat(links).join("|");`,
    expected: "frDCLmXSM|0|preconnect https://a.example   |preload /b.png image  high"
  },
  {
    id: "dom-browser-reason",
    feature: "react-dom.browser",
    entries: { "react-dom": ["browser"] },
    run: `const reason: any = browser("needs a window");
      return [reason._reason, String((browser() as any)._reason)].join();`,
    expected: "needs a window,undefined"
  },
  {
    id: "dom-portal",
    feature: "react-dom.createPortal",
    imports: ["createElement"],
    entries: {
      "react-dom/client": ["createRoot"],
      "react-dom": ["createPortal", "flushSync"]
    },
    run: `${host}
      const other: any = document.createElement("section");
      document.body.appendChild(other);
      let clicks = 0;
      const root: any = createRoot(host);
      flushSync(() => root.render(createElement("div", { onClick: () => { clicks++; } }, "in",
        createPortal(createElement("button", null, "out"), other))));
      other.querySelector("button").click();
      const seen = [host.innerHTML, other.innerHTML, clicks];
      flushSync(() => root.unmount());
      return seen.concat(other.innerHTML).join("|");`,
    expected: "<div>in</div>|<button>out</button>|1|"
  },
  {
    id: "dom-flush-sync",
    feature: "react-dom.flushSync",
    imports: ["createElement", "useState"],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      let change: any;
      const View = component(() => {
        const [n, set] = useState(0);
        change = set;
        return createElement("p", null, n);
      });
      flushSync(() => (createRoot(host) as any).render(createElement(View)));
      change(1);
      const waiting = host.textContent;
      const result = flushSync(() => { change(2); return "result"; });
      return [waiting, host.textContent, result].join();`,
    expected: "0,2,result"
  },
  resourceHint(
    "preconnect",
    `preconnect("https://a.example", { crossOrigin: "anonymous" });`,
    "LINK preconnect https://a.example"
  ),
  resourceHint(
    "prefetchDNS",
    `prefetchDNS("https://a.example");`,
    "LINK dns-prefetch https://a.example"
  ),
  resourceHint(
    "preload",
    `preload("/a.css", { as: "style" });`,
    "LINK preload /a.css style"
  ),
  resourceHint(
    "preloadModule",
    `preloadModule("/a.js", { as: "script" });`,
    "LINK modulepreload /a.js"
  ),
  resourceHint("preinit", `preinit("/a.js", { as: "script" });`, "SCRIPT  /a.js"),
  resourceHint(
    "preinitModule",
    `preinitModule("/a.js", { as: "script" });`,
    "SCRIPT  /a.js  module"
  ),
  {
    id: "dom-request-form-reset",
    feature: "react-dom.requestFormReset",
    imports: ["createElement", "startTransition"],
    entries: {
      "react-dom/client": ["createRoot"],
      "react-dom": ["requestFormReset", "flushSync"]
    },
    run: `${host}
      flushSync(() => (createRoot(host) as any).render(createElement("form", null,
        createElement("input", { name: "a", defaultValue: "start" }))));
      const field = host.querySelector("input");
      field.value = "typed";
      startTransition(() => { requestFormReset(host.querySelector("form")); });
      await tick();
      return field.value;`,
    expected: "start"
  },
  {
    id: "dom-batched-updates",
    feature: "react-dom.unstable_batchedUpdates",
    entries: { "react-dom": ["unstable_batchedUpdates"] },
    run: `return unstable_batchedUpdates((value: any) => value + 1, 4);`,
    expected: "5"
  },
  {
    id: "dom-form-state",
    feature: "react-dom.useFormState",
    imports: ["createElement", "startTransition"],
    entries: {
      "react-dom/client": ["createRoot"],
      "react-dom": ["useFormState", "flushSync"]
    },
    run: `${host}
      let add: any;
      const View = component(() => {
        const [total, action] = useFormState((state: any, value: any) => state + value, 1);
        add = action;
        return createElement("p", null, total);
      });
      flushSync(() => (createRoot(host) as any).render(createElement(View)));
      const before = host.textContent;
      startTransition(() => { add(4); });
      await tick();
      return before + "," + host.textContent;`,
    expected: "1,5"
  },
  {
    id: "dom-form-status",
    feature: "react-dom.useFormStatus",
    imports: ["createElement"],
    entries: {
      "react-dom/client": ["createRoot"],
      "react-dom": ["useFormStatus", "flushSync"]
    },
    run: `${host}
      let finish: any;
      const Status = component(() => {
        const status: any = useFormStatus();
        return createElement("p", null, status.pending ? "busy " + status.data.get("a") : "idle");
      });
      flushSync(() => (createRoot(host) as any).render(createElement("form",
        { action: () => new Promise((resolve) => { finish = resolve; }) },
        createElement("input", { name: "a", defaultValue: "v" }), createElement(Status))));
      const seen = [host.textContent];
      host.querySelector("form").requestSubmit();
      await tick();
      seen.push(host.textContent);
      finish();
      await tick();
      return seen.concat(host.textContent).join();`,
    expected: "idle,busy v,idle"
  },
  {
    id: "client-create-root",
    feature: "react-dom/client.createRoot",
    imports: [
      "createElement",
      "useState",
      "useTransition",
      "useDeferredValue",
      "useEffect"
    ],
    entries: { "react-dom/client": ["createRoot"], "react-dom": ["flushSync"] },
    run: `${host}
      host.innerHTML = "<i>old</i>";
      const log: string[] = [];
      const View = component((props: any) => {
        const [n, set] = useState(0);
        const [, start] = useTransition();
        const deferred = useDeferredValue(n);
        useEffect(() => { log.push("on"); return () => { log.push("off"); }; }, []);
        return createElement("button", { className: "c" + n, title: props.title,
          onClick: () => start(() => { set((value: number) => value + 1); }) }, n, "/", deferred);
      });
      const root: any = createRoot(host);
      flushSync(() => root.render(createElement(View, { title: "a" })));
      const node = host.firstChild;
      const seen = [host.innerHTML];
      node.click();
      await tick();
      flushSync(() => root.render(createElement(View, { title: "b" })));
      seen.push(host.innerHTML, String(node === host.firstChild));
      root.unmount();
      await tick();
      return seen.concat(host.innerHTML, log.join(" ")).join("|");`,
    expected:
      '<button class="c0" title="a">0/0</button>|<button class="c1" title="b">1/1</button>|true||on off'
  },
  {
    id: "client-hydrate-root",
    feature: "react-dom/client.hydrateRoot",
    imports: ["createElement", "useState", "useId", "Suspense"],
    entries: {
      "react-dom/client": ["hydrateRoot"],
      "react-dom": ["flushSync"],
      "react-dom/server": ["renderToString"]
    },
    run: `${host}
      const Field = component((props: any) => {
        const id = useId();
        const [n, set] = useState(props.start);
        return createElement("p", { id }, "n ", n,
          createElement("button", { onClick: () => flushSync(() => set(n + 1)) }, "+"));
      });
      const app = () => createElement("main", null, createElement(Field, { start: 3 }),
        createElement(Suspense, { fallback: "wait" }, createElement(Field, { start: 8 })));
      host.innerHTML = renderToString(app());
      const nodes = Array.from(host.querySelectorAll("p"));
      const ids = nodes.map((node: any) => node.id).join();
      hydrateRoot(host, app());
      await tick();
      for (const button of Array.from(host.querySelectorAll("button"))) (button as any).click();
      const after = Array.from(host.querySelectorAll("p"));
      return [host.textContent, String(ids === after.map((node: any) => node.id).join()),
        String(nodes.every((node, i) => node === after[i]))].join();`,
    expected: "n 4+n 9+,true,true"
  },
  {
    id: "server-string",
    feature: "react-dom/server.renderToString",
    imports: [
      "createElement",
      "useId",
      "useState",
      "useEffect",
      "Suspense",
      "createContext",
      "useContext"
    ],
    entries: { "react-dom/server": ["renderToString"] },
    run: `const Theme = createContext("light");
      const Item = component((props: any) => {
        const id = useId();
        const second = useId();
        const [n] = useState(() => props.start * 2);
        useEffect(() => { throw new Error("effects never run"); }, []);
        return createElement("li", { id, "data-second": second }, useContext(Theme), " ", n, props.children);
      });
      return renderToString(createElement(Theme.Provider, { value: "dark" },
        createElement("ul", { className: "a b", htmlFor: "x", tabIndex: 2, hidden: true,
          disabled: false, "aria-hidden": false, title: "<\\"&'>",
          style: { color: "red", marginTop: 4, lineHeight: 2, "--q": 3, WebkitBoxFlex: 1 } },
          createElement(Item, { start: 1 }, createElement(Item, { start: 5 })),
          [1, 2].map((start) => createElement(Item, { key: start, start })),
          null, true, createElement("br"), "a", 1, "<b>"),
        createElement(Suspense, { fallback: "f" }, createElement("b", null, "k"))));`,
    node: true,
    expected:
      '<ul class="a b" for="x" tabindex="2" hidden="" aria-hidden="false" title="&lt;&quot;&amp;&#x27;&gt;" style="color:red;margin-top:4px;line-height:2;--q:3;-webkit-box-flex:1"><li id="_R_5_" data-second="_R_5H1_">dark<!-- --> <!-- -->2<li id="_R_i5_" data-second="_R_i5H1_">dark<!-- --> <!-- -->10</li></li><li id="_R_29_" data-second="_R_29H1_">dark<!-- --> <!-- -->2</li><li id="_R_49_" data-second="_R_49H1_">dark<!-- --> <!-- -->4</li><br/>a<!-- -->1<!-- -->&lt;b&gt;</ul><!--$--><b>k</b><!--/$-->'
  },
  {
    id: "server-static-markup",
    feature: "react-dom/server.renderToStaticMarkup",
    imports: ["createElement", "Fragment"],
    entries: { "react-dom/server": ["renderToStaticMarkup"] },
    run: `const h: any = createElement;
      return renderToStaticMarkup(h(Fragment, null, "x", "y",
        h("input", { value: "v", checked: true, readOnly: true }),
        h("input", { defaultValue: "d", defaultChecked: true }),
        h("textarea", { defaultValue: "\\nq<" }),
        h("select", { defaultValue: "2" }, h("option", { value: "1" }, "one"),
          h("option", { value: "2" }, "two")),
        h("p", { dangerouslySetInnerHTML: { __html: "<b>k</b>" } }),
        h("a", { href: "javascript:x", download: true, draggable: false, onClick() {} }),
        h("svg", { viewBox: "0 0 1 1", strokeLinecap: "round", xlinkHref: "#z" }),
        h("video", { muted: true, playsInline: true, crossOrigin: "anonymous" })));`,
    node: true,
    expected:
      'xy<input readOnly="" checked="" value="v"/><input checked="" value="d"/><textarea>\n\nq&lt;</textarea><select><option value="1">one</option><option value="2" selected="">two</option></select><p><b>k</b></p><a href="javascript:throw new Error(&#x27;React has blocked a javascript: URL as a security precaution.&#x27;)" download="" draggable="false"></a><svg viewBox="0 0 1 1" stroke-linecap="round" xlink:href="#z"></svg><video muted="" playsInline="" crossorigin="anonymous"></video>'
  },
  {
    id: "server-pipeable-stream",
    feature: "react-dom/server.renderToPipeableStream",
    imports: streamed,
    entries: { "react-dom/server": ["renderToPipeableStream"] },
    node: true,
    run: `${late}
      ${decode}
      const log: string[] = [];
      let text = "";
      await new Promise((done: any) => {
        const stream: any = renderToPipeableStream(app(), {
          onShellReady() {
            log.push("shell");
            stream.pipe(sink(
              (part: any) => { text += chars(part); },
              done));
            setTimeout(() => {
              log.push(plain(text));
              finish("late");
            }, 20);
          },
          onAllReady() { log.push("all"); }
        });
      });
      return log.concat(plain(text)).join("|");`,
    expected:
      'shell|<main>top<!--$?--><template></template><i>wait</i><!--/$--></main>|all|<main>top<!--$?--><template></template><i>wait</i><!--/$--></main><div hidden id="S:0"><b>late</b></div>'
  },
  {
    id: "server-readable-stream",
    feature: "react-dom/server.renderToReadableStream",
    imports: streamed,
    entries: { "react-dom/server": ["renderToReadableStream"] },
    node: true,
    run: `${late}
      ${decode}
      const stream: any = await renderToReadableStream(app());
      setTimeout(() => finish("late"), 10);
      await stream.allReady;
      const Broken = component(() => { throw new Error("broken"); });
      let failure = "";
      try {
        await renderToReadableStream(createElement(Broken), { onError() {} });
      } catch (error: any) {
        failure = error.message;
      }
      return plain(await read(stream)) + failure;`,
    expected: "<main>top<!--$--><b>late</b><!--/$--></main>broken"
  },
  ...(
    [
      ["react-dom/server", "resume", "prerender"],
      ["react-dom/server", "resumeToPipeableStream", "prerender"],
      ["react-dom/static", "resumeAndPrerender", "prerender"],
      ["react-dom/static", "resumeAndPrerenderToNodeStream", "prerenderToNodeStream"]
    ] as const
  ).map(([entry, name, start]): Entry => ({
    id: `server-${name.toLowerCase()}`,
    feature: `${entry}.${name}`,
    imports: streamed,
    entries:
      entry === "react-dom/static"
        ? { [entry]: [start, name] }
        : { "react-dom/static": [start], [entry]: [name] },
    node: true,
    run: `${late}
        ${decode}
        const text = async (stream: any) => {
          if (stream.getReader) return read(stream);
          return new Promise((done: any) => {
            let all = "";
            const take = (part: any) => {
              all += chars(part);
            };
            if (stream.on) {
              stream.on("data", take);
              stream.on("end", () => done(all));
            } else {
              stream.pipe(sink(take, () => done(all)));
            }
          });
        };
        const controller = new AbortController();
        const pending: any = ${start}(app(), { signal: controller.signal, onError() {} });
        await tick();
        controller.abort("stop");
        const first: any = await pending;
        const shell = plain((await text(first.prelude)) as string);
        const state = JSON.parse(JSON.stringify(first.postponed));
        finish("later");
        await tick();
        const next: any = await ${name}(app(), state);
        return shell + "|" + plain((await text(next.prelude ?? next)) as string) +
          "|" + String(next.postponed ?? null);`,
    expected:
      '<main>top<!--$?--><template></template><i>wait</i><!--/$--></main>|<div hidden id="S:0"><b>later</b></div>|null'
  })),
  ...(["prerender", "prerenderToNodeStream"] as const).map((name): Entry => ({
    id: `static-${name.toLowerCase()}`,
    feature: `react-dom/static.${name}`,
    imports: streamed,
    entries: { "react-dom/static": [name] },
    node: true,
    run: `${late}
        ${decode}
        setTimeout(() => finish("ready"), 10);
        const result: any = await ${name}(app());
        const stream = result.prelude;
        const html: any = stream.getReader ? await read(stream) : await new Promise((done: any) => {
          let all = "";
          stream.on("data", (part: any) => {
            all += chars(part);
          });
          stream.on("end", () => done(all));
        });
        return plain(html) + String(result.postponed);`,
    expected: "<main>top<!--$--><b>ready</b><!--/$--></main>null"
  })),
  {
    id: "test-utils-act",
    feature: "react-dom/test-utils.act",
    imports: ["createElement", "useState", "useEffect", "startTransition"],
    entries: { "react-dom/client": ["createRoot"], "react-dom/test-utils": ["act"] },
    development: true,
    run: `${host}
      const log: string[] = [];
      let change: any;
      const View = component(() => {
        const [n, set] = useState(0);
        change = set;
        useEffect(() => { log.push("effect " + n); }, [n]);
        return createElement("p", null, n);
      });
      const root: any = createRoot(host);
      act(() => { root.render(createElement(View)); });
      const seen = [host.textContent];
      act(() => { change(1); change((value: number) => value + 1); });
      seen.push(host.textContent);
      await act(async () => { await tick(); startTransition(() => { change(7); }); });
      seen.push(host.textContent);
      return seen.concat(log).join();`,
    expected: "0,2,7,effect 0,effect 2,effect 7"
  }
];

export const entryCases: Probe[] = entries.map((entry) => ({
  ...entry,
  source: "",
  ready: ["#probe.done"],
  expected: [entry.expected]
}));
