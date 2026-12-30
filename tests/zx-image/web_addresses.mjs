const set = (a, k, v) => {
  const u = new URL(a);
  u[k] = v;
  print(k, JSON.stringify(v), u.href);
};
const S = "https://u:p@ex.com:8080/a/b?q#h";
for (const v of ["/books/", "x y", "", "a?b#c", "../z", "\\w", "/%7Ea/é"])
  set(S, "pathname", v);
for (const v of ["8081", "443", "", "99999", "80x", "x", "0", "00080"])
  set(S, "port", v);
for (const v of ["new.org", "new.org:90", "", "new.org/x", "EXAMPLE.net"])
  set(S, "hostname", v);
for (const v of ["new.org", "new.org:90", "new.org:443", "new.org:", "", "new.org:9/x"])
  set(S, "host", v);
for (const v of ["http", "http:", "ftp:x", "foo", "ws:", "file", "1a", "", "HTTP"])
  set(S, "protocol", v);
set("http://e.com:443/", "protocol", "https");
set("data:abc", "pathname", "x");
set("data:abc", "host", "x");
set("data:abc", "port", "1");
set("foo:abc", "protocol", "bar");
set("foo://h/p", "pathname", "");
set("foo://h/p", "hostname", "");
set("foo://h/p", "port", "443");
set("file:///a/b", "host", "h");
set("file:///a/b", "port", "8");
set("file:///a/b", "pathname", "c");
set("file:///a/b", "protocol", "http");
const show = (...a) => {
  try {
    const p = new URLPattern(...a);
    print(
      JSON.stringify(a),
      [
        p.protocol,
        p.username,
        p.password,
        p.hostname,
        p.port,
        p.pathname,
        p.search,
        p.hash
      ].join(" | "),
      p.hasRegExpGroups
    );
    return p;
  } catch (e) {
    print(JSON.stringify(a), e.name);
  }
};
const ex = (p, ...a) => {
  const r = p?.exec(...a);
  print(
    "  ",
    JSON.stringify(a),
    r &&
      JSON.stringify(
        Object.fromEntries(
          Object.entries(r)
            .filter(([k, v]) => k !== "inputs" && Object.keys(v.groups).length)
            .map(([k, v]) => [k, v.groups])
        )
      )
  );
};
let p;
p = show("https://example.com/books/:id");
ex(p, "https://example.com/books/1");
ex(p, "https://example.com/books/");
p = show("https://*.example.com/:a/:b?");
ex(p, "https://x.y.example.com/q");
ex(p, "https://x.example.com/q/r");
p = show("/foo/*", "https://a.b:8080/x?y#z");
ex(p, "https://a.b:8080/foo/bar/baz");
p = show("data\\:text/*");
ex(p, "data:text/plain");
p = show("data:foobar");
p = show("https://a.com:(80|8080)/{x/}*y+?q=:v#:h");
p = show({ pathname: "/{:a}-{:b}.html" });
ex(p, { pathname: "/x-y.html" });
p = show({ pathname: "/:a(\\d+){.:ext}?" });
ex(p, { pathname: "/12.png" });
ex(p, { pathname: "/12" });
p = show({ pathname: "{/:x}+" });
ex(p, { pathname: "/a/b/c" });
p = show({ pathname: "/a{b}c" });
p = show({ pathname: ":a:b" });
p = show({ pathname: "/(.*)/([^\\/]+?)" });
p = show({ pathname: "/:a*x" });
p = show({ pathname: "/caf\u00e9/ x" });
p = show({ hostname: "xn--caf-dma.com" });
p = show({ port: "80", protocol: "http" });
p = show({ port: "x" });
p = show({ search: "?a=:b", hash: "#:c" });
ex(p, { search: "a=1", hash: "z" });
p = show("http{s}?://:user::pass@host.com");
ex(p, "https://u:p@host.com/");
p = show({ pathname: "/:a/:a" });
p = show({ pathname: "/(" });
p = show({ pathname: "{a" });
p = show("");
p = show();
p = show({});
p = show("https://[\\:\\:1]/x");
p = show({ hostname: "[::1]" });
p = show({ pathname: "a/b", baseURL: "https://h.com/c/d?e" });
p = show({ search: "x", baseURL: "https://h.com/c/d?e#f" });
p = show("?q=1", "https://h.com/c");
p = show("#x", "https://h.com/c?d");
p = show({ protocol: "javascript", pathname: "x y" });
p = show("https://h.com/A", { ignoreCase: true });
ex(p, "https://h.com/a");
p = show("https://h.com", undefined);
p = show({ pathname: "*" });
p = show({ pathname: "/*?" });
p = show({ pathname: "/x**" });
p = show("https://example.com/?a");
p = show("https://example.com?a");
p = show("https://example.com#b");
p = show("foo://bar/x");
p = show("https://example.com:8080");
p = show("https://example.com/:id?x");
