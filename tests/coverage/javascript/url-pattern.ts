import type { browserProbes } from "./browser.ts";

const setup = `const p=new window.URLPattern({hostname:':sub.example.org',pathname:'/item/:id([0-9]+)'});const url='https://shop.example.org/item/42';`;

export function urlPattern({ run, group }: ReturnType<typeof browserProbes>) {
  run(
    "URLPattern",
    setup +
      `print(p instanceof window.URLPattern,Object.prototype.toString.call(p));try{new window.URLPattern('/relative');}catch(e){print((e as Error).name);}`
  );
  group("URLPattern", setup, {
    prototype: `print(Object.getPrototypeOf(p)===window.URLPattern.prototype,window.URLPattern.prototype.constructor===window.URLPattern);`,
    hasRegExpGroups: `print(p.hasRegExpGroups,new window.URLPattern({pathname:'/item/:id'}).hasRegExpGroups);`,
    test: `print(p.test(url),p.test('/item/7',url),p.test('/item/no',url),p.test('not a URL'));`,
    exec: `const hit=p.exec(url)!;print(hit.hostname.groups.sub,hit.pathname.groups.id,p.exec('https://shop.example.org/item/x')===null);`
  });
  group(
    "URLPatternComponentResult",
    setup + `const part:URLPatternComponentResult=p.exec(url)!.pathname;`,
    {
      input: `print(part.input,part.input===p.exec('/item/9',url)!.pathname.input);`,
      groups: `print(Object.keys(part.groups).join(),part.groups.id,p.exec('/item/9',url)!.pathname.groups.id);`
    }
  );
  run(
    "URLPatternResult.inputs",
    setup +
      `const hit:URLPatternResult=p.exec('/item/9',url)!;print(hit.inputs.length,hit.inputs[0],hit.inputs[1],p.exec(url)!.inputs.length);`
  );
  run(
    "URLPatternInit.baseURL",
    `const o:URLPatternInit={baseURL:'https://example.org/a/b',pathname:'item/:id'};const p=new window.URLPattern(o);print(p.hostname,p.pathname,p.test('https://example.org/a/item/1'));`
  );
  run(
    "URLPatternOptions.ignoreCase",
    `const o:URLPatternOptions={ignoreCase:true};const init={pathname:'/Shop/:id'};const input={pathname:'/shop/AbC'};print(new window.URLPattern(init).test(input),new window.URLPattern(init,o).exec(input)!.pathname.groups.id);`
  );
  for (const [key, value, other] of [
    ["protocol", "https", "http"],
    ["username", "reader", "writer"],
    ["password", "sample", "other"],
    ["hostname", "example.org", "example.com"],
    ["port", "8181", "9191"],
    ["pathname", "/a/b", "/x"],
    ["search", "q=abc", "q=xyz"],
    ["hash", "chapter", "footer"]
  ]) {
    const init = `const init:URLPatternInit={${key}:'${value}'};const p=new window.URLPattern(init);`;
    run(
      "URLPattern." + key,
      init +
        `print(p.${key},new window.URLPattern({}).${key},Reflect.set(p,'${key}','other'));`
    );
    run(
      "URLPatternInit." + key,
      init +
        `print(p.test(init));init.${key}='${other}';print(p.test(init),new window.URLPattern(init).test(init));`
    );
    run(
      "URLPatternResult." + key,
      `const p=new window.URLPattern({${key}:'*'});const result:URLPatternResult=p.exec({${key}:'${value}'})!;print(result.${key}.input,result.${key}.groups['0']);`
    );
  }
}
