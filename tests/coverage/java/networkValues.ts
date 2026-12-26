import type { Case } from "./cases.ts";

export const networkValues: Case[] = [];
const str = "java.lang.String",
  obj = "java.lang.Object",
  uri = "java.net.URI",
  url = "java.net.URL",
  cookie = "java.net.HttpCookie";

function add(type: string, sig: string, setup: string, expression: string) {
  const api = type + "." + sig;
  networkValues.push({
    api,
    id: "network-value-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expression});}catch(Exception e){throw new RuntimeException("unexpected value error");}`,
    expression: "out"
  });
}

const address = '"https://u%20s@ziran-lang.org:8443/docs/a%20b?q=blue%20sky#ch%202"';
const u = `var a=new ${uri}(${address});`,
  v = `var a=new ${url}(${address});`;
for (const [sig, args] of [
  [str, address],
  [[str, str, str].join(","), '"mailto","user name@ziran-lang.org","fragment"'],
  [[str, str, str, str].join(","), '"https","ziran-lang.org","/a b","part one"'],
  [
    [str, str, str, str, str].join(","),
    '"https","ziran-lang.org:80","/a b","x=5","part"'
  ],
  [
    [str, str, str, "int", str, str, str].join(","),
    '"https","user name","ziran-lang.org",8040,"/docs","k=a b","end"'
  ]
]) {
  add(uri, `URI(${sig})`, "", `new ${uri}(${args}).toString()`);
}
for (const op of [
  "getScheme",
  "getSchemeSpecificPart",
  "getRawSchemeSpecificPart",
  "getAuthority",
  "getRawAuthority",
  "getHost",
  "getPort",
  "getUserInfo",
  "getRawUserInfo",
  "getQuery",
  "getRawQuery",
  "getPath",
  "getRawPath",
  "getFragment",
  "getRawFragment",
  "isAbsolute",
  "toString"
]) {
  add(uri, op + "()", u, `a.${op}()`);
}
add(uri, "isOpaque()", "", `${uri}.create("mailto:dev@ziran-lang.org").isOpaque()`);
add(uri, `create(${str})`, "", `${uri}.create(${address}).getPath()`);
add(
  uri,
  "toASCIIString()",
  "",
  `${uri}.create("https://ziran-lang.org/café").toASCIIString()`
);
add(uri, "parseServerAuthority()", u, "a.parseServerAuthority().getHost()");
add(uri, "toURL()", u, "a.toURL().getFile()");
add(uri, "normalize()", "", `${uri}.create("/a/./b/../c/").normalize().toString()`);
for (const type of [str, uri]) {
  add(
    uri,
    `resolve(${type})`,
    u,
    `a.resolve(${type === str ? '"../images?a=1"' : `${uri}.create("../other#x")`}).toString()`
  );
}
add(
  uri,
  `relativize(${uri})`,
  "",
  `${uri}.create("/a").relativize(${uri}.create("/a/b?q=1")).toString()`
);
add(
  uri,
  `equals(${obj})`,
  "",
  `${uri}.create("HTTP://ZIRAN-LANG.ORG/%7e").equals(${uri}.create("http://ziran-lang.org/%7E"))`
);
add(
  uri,
  `compareTo(${uri})`,
  "",
  `${uri}.create("/alpha").compareTo(${uri}.create("/bravo"))`
);
const handler = "java.net.URLStreamHandler";
for (const [sig, args] of [
  [str, address],
  [`${str},${str},${str}`, '"https","ziran-lang.org","/a?q=2"'],
  [`${str},${str},int,${str}`, '"http","ziran-lang.org",8081,"/p#b"'],
  [`${str},${str},int,${str},${handler}`, '"https","ziran-lang.org",8443,"/p",null'],
  [`${url},${str}`, 'a,"../q"'],
  [`${url},${str},${handler}`, 'a,"/q",null']
]) {
  add(url, `URL(${sig})`, v, `new ${url}(${args}).toString()`);
}
for (const op of [
  "getProtocol",
  "getAuthority",
  "getUserInfo",
  "getHost",
  "getPort",
  "getDefaultPort",
  "getPath",
  "getQuery",
  "getRef",
  "getFile",
  "toString",
  "toExternalForm"
]) {
  add(url, op + "()", v, `a.${op}()`);
}
add(url, "toURI()", v, "a.toURI().getPath()");
add(url, `of(${uri},${handler})`, u, `${url}.of(a,null).getPath()`);
for (const op of ["equals", "sameFile"]) {
  add(
    url,
    `${op}(${op === "equals" ? obj : url})`,
    `var a=new ${url}("http://127.0.0.1/hello#anchor");`,
    `a.${op}(new ${url}("http://127.0.0.1:80/hello#other"))`
  );
}
for (const type of ["URLEncoder", "URLDecoder"]) {
  for (const named of [false, true]) {
    const encode = type === "URLEncoder",
      op = encode ? "encode" : "decode",
      owner = "java.net." + type;
    add(
      owner,
      `${op}(${str}${named ? "," + str : ""})`,
      "",
      `${owner}.${op}(${encode ? '"a b+é?"' : '"a+b%2B%C3%A9%3F"'}${named ? ',"UTF-8"' : ""})`
    );
  }
}
const c = `var a=new ${cookie}("Language","Java");`;
add(cookie, `HttpCookie(${str},${str})`, c, 'a.getName()+"="+a.getValue()');
add(cookie, "getName()", c, "a.getName()");
add(cookie, "clone()", c, "a.clone().toString()");
add(
  cookie,
  `domainMatches(${str},${str})`,
  "",
  `${cookie}.domainMatches(".ziran-lang.org","docs.ziran-lang.org")`
);
for (const [key, type, value] of [
  ["Comment", str, '"user choice"'],
  ["CommentURL", str, '"https://ziran-lang.org/"'],
  ["Domain", str, '".ZIRAN-LANG.ORG"'],
  ["Path", str, '"/docs"'],
  ["Value", str, '"C99"'],
  ["Portlist", str, '"80,443"'],
  ["MaxAge", "long", "120"],
  ["Discard", "boolean", "true"],
  ["HttpOnly", "boolean", "true"],
  ["Secure", "boolean", "true"],
  ["Version", "int", "0"]
]) {
  const get = (key === "HttpOnly" ? "is" : "get") + key + "()";
  const set = `a.set${key}(${value});`;
  add(cookie, `set${key}(${type})`, c + set, "a." + get);
  add(cookie, get, c + set, "a." + get);
}
add(cookie, "hasExpired()", c + "a.setMaxAge(0);", "a.hasExpired()");
add(cookie, "hashCode()", c + 'a.setPath("/docs");', "a.hashCode()");
add(
  cookie,
  "toString()",
  c + 'a.setDomain("ziran-lang.org");a.setPath("/");',
  "a.toString()"
);
add(cookie, `equals(${obj})`, c, `a.equals(new ${cookie}("language","C99"))`);
