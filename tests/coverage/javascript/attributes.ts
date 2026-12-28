import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Check both directions of reflection. Expando properties cannot satisfy the
// tests because the corresponding attribute must also change and disappear.
export function attributes(p: Probes) {
  const cases: [string, string, string, string?, string?][] = [
    ["Anchor", "a", "name charset coords rev shape"],
    ["Area", "area", "", "noHref"],
    ["Body", "body", "aLink bgColor link text vLink"],
    ["BR", "br", "clear"],
    ["Canvas", "canvas", "", "", "height width"],
    ["Directory", "dir", "", "compact"],
    ["Div", "div", "align"],
    ["DList", "dl", "", "compact"],
    ["Embed", "embed", "align name"],
    ["Font", "font", "color face size"],
    ["Form", "form", "rel"],
    [
      "Frame",
      "frame",
      "frameBorder marginHeight marginWidth name scrolling",
      "noResize"
    ],
    ["FrameSet", "frameset", "cols rows"],
    ["Heading", "h2", "align"],
    ["HR", "hr", "align color size width", "noShade"],
    ["Html", "html", "version"],
    ["IFrame", "iframe", "align frameBorder marginHeight marginWidth scrolling"],
    ["Image", "img", "align border name", "", "height width hspace vspace"],
    ["Input", "input", "align useMap", "webkitdirectory", "maxLength minLength size"],
    ["Legend", "legend", "align"],
    ["LI", "li", "type", "", "value"],
    ["Link", "link", "charset rev target"],
    [
      "Marquee",
      "marquee",
      "behavior bgColor direction height width",
      "trueSpeed",
      "hspace vspace scrollAmount scrollDelay"
    ],
    ["Menu", "menu", "", "compact"],
    ["Meta", "meta", "scheme"],
    [
      "Object",
      "object",
      "align archive border code codeType standby useMap",
      "declare",
      "hspace vspace"
    ],
    ["OList", "ol", "", "compact", "start"],
    ["Paragraph", "p", "align"],
    ["Param", "param", "name type value valueType"],
    ["Pre", "pre", "", "", "width"],
    ["Script", "script", "charset event htmlFor"],
    ["Select", "select", "", "", "size"],
    ["Source", "source", "", "", "height width"],
    ["Style", "style", "type"],
    ["TableCaption", "caption", "align"],
    [
      "TableCell",
      "td",
      "align axis bgColor ch chOff height vAlign width",
      "noWrap",
      "colSpan rowSpan"
    ],
    ["TableCol", "col", "align ch chOff vAlign width", "", "span"],
    [
      "Table",
      "table",
      "align bgColor border cellPadding cellSpacing frame rules summary width"
    ],
    ["TableRow", "tr", "align bgColor ch chOff vAlign"],
    ["TableSection", "tbody", "align ch chOff vAlign"],
    ["TextArea", "textarea", "", "", "cols rows minLength maxLength"],
    ["UList", "ul", "type", "compact"],
    ["Video", "video", "", "disablePictureInPicture", "height width"]
  ];
  const aliases: Record<string, string> = {
    ch: "char",
    chOff: "charoff",
    htmlFor: "for"
  };
  for (const [owner, tag, strings, flags = "", integers = ""] of cases) {
    for (const key of `${strings} ${flags} ${integers}`.trim().split(/\s+/)) {
      const attribute = aliases[key] ?? key.toLowerCase();
      const flag = flags.split(" ").includes(key);
      const integer = integers.split(" ").includes(key);
      const setValue = flag ? "true" : integer ? "13" : '"Ab 5"';
      const setAttribute = integer ? "27" : "Other";
      p.run(
        `HTML${owner}Element.${key}`,
        `const el=document.createElement("${tag}");
        print(el.${key});
        el.${key}=${setValue};print(el.getAttribute("${attribute}"),el.${key});
        el.setAttribute("${attribute}","${setAttribute}");print(el.${key});
        el.removeAttribute("${attribute}");print(el.${key});`,
        flag
          ? "false\n true\ntrue\nfalse"
          : integer
            ? undefined
            : "\nAb 5 Ab 5\nOther\n"
      );
      p.programs[p.programs.length - 1].browser = true;
    }
  }
  reflectedAttributes(p);
}

// Detached elements exercise the property and content attribute separately.
// about:blank references keep URL reflection independent of the test page.
function reflectedAttributes(p: Probes) {
  const { run } = browserProbes(p);
  const urls = [
    ["Base", "base", "href"],
    ["Button", "button", "formAction"],
    ["Embed", "embed", "src"],
    ["Form", "form", "action"],
    ["Frame", "frame", "longDesc"],
    ["Image", "img", "longDesc src"],
    ["Input", "input", "formAction src"],
    ["Link", "link", "href"],
    ["Media", "audio", "src"],
    ["Mod", "ins", "cite"],
    ["Object", "object", "data"],
    ["Quote", "q", "cite"],
    ["Script", "script", "src"],
    ["Source", "source", "src"],
    ["Track", "track", "src"],
    ["Video", "video", "poster"]
  ];
  for (const [owner, tag, keys] of urls) {
    for (const key of keys.split(" ")) {
      const attr = key.toLowerCase();
      run(
        `HTML${owner}Element.${key}`,
        `const el=document.createElement("${tag}");
    el.${key}="about:blank#first";print(el.${key},el.getAttribute("${attr}"));
    el.setAttribute("${attr}","about:blank#next");print(el.${key});
    el.removeAttribute("${attr}");print(el.hasAttribute("${attr}"));`
      );
    }
  }
  const keywords = [
    ["Anchor", "a", "referrerPolicy", "origin"],
    ["Area", "area", "referrerPolicy", "same-origin"],
    ["Button", "button", "formMethod", "post"],
    ["Button", "button", "formEnctype", "text/plain"],
    ["Input", "input", "formMethod", "dialog"],
    ["Input", "input", "formEnctype", "multipart/form-data"],
    ["Image", "img", "decoding", "async"],
    ["Link", "link", "as", "image"],
    ["TableCell", "th", "scope", "colgroup"],
    ["Template", "template", "shadowRootMode", "closed"]
  ];
  for (const [owner, tag] of [
    ["Image", "img"],
    ["Link", "link"],
    ["Script", "script"]
  ]) {
    keywords.push(
      [owner, tag, "referrerPolicy", "no-referrer"],
      [owner, tag, "crossOrigin", "use-credentials"],
      [owner, tag, "fetchPriority", "high"]
    );
  }
  for (const [owner, tag, key, value] of keywords) {
    const attr = key.toLowerCase();
    run(
      `HTML${owner}Element.${key}`,
      `const el=document.createElement("${tag}");
   print(JSON.stringify(el.${key}));el.${key}="${value}";print(el.getAttribute("${attr}"));
   el.setAttribute("${attr}","${value.toUpperCase()}");print(el.${key});
   el.setAttribute("${attr}","invalid");print(JSON.stringify(el.${key}));
   el.removeAttribute("${attr}");print(JSON.stringify(el.${key}));`
    );
  }
  for (const [owner, tag, key, attr, token] of [
    ["Anchor", "a", "relList", "rel", "noopener"],
    ["Area", "area", "relList", "rel", "opener"],
    ["Link", "link", "relList", "rel", "stylesheet"],
    ["Link", "link", "sizes", "sizes", "32x32"],
    ["Link", "link", "blocking", "blocking", "render"],
    ["Script", "script", "blocking", "blocking", "render"],
    ["Style", "style", "blocking", "blocking", "render"]
  ]) {
    run(
      `HTML${owner}Element.${key}`,
      `const el=document.createElement("${tag}"),tokens=el.${key};
   tokens.add("${token}","${token}");print(tokens.length,el.getAttribute("${attr}"));
   el.setAttribute("${attr}","first second");print(tokens===el.${key},tokens.item(1),tokens.contains("${token}"));`
    );
  }
  for (const key of ["username", "password"]) {
    run(
      `HTMLHyperlinkElementUtils.${key}`,
      `
      for(const tag of ['a','area'] as const){
        const link=document.createElement(tag);link.${key}='ignored';print(link.hasAttribute('href'),link.${key}==='');
        link.href='https://one:two@ziran-lang.org:8443/a?q=1#f';print(link.${key},link.hostname,link.origin);
        link.${key}='x y@/?:#é';print(link.${key},link.getAttribute('href'));
        link.${key}='';print(link.href);
        link.href='mailto:info@ziran-lang.org';link.${key}='ignored';print(link.href);
      }
      const url=new URL('https://ziran-lang.org/path?x=1#hash');const params=url.searchParams;
      url.${key}='a:b@';print(url.${key},url.href,url.searchParams===params,params.get('x'));
      url.${key}='';print(url.href);`
    );
  }
  for (const key of [
    "hash",
    "host",
    "hostname",
    "href",
    "origin",
    "pathname",
    "port",
    "protocol",
    "search",
    "toString"
  ]) {
    const read = key === "toString" ? "link.toString()" : `link.${key}`;
    run(
      `HTMLHyperlinkElementUtils.${key}`,
      `const link=document.createElement("a");
    link.href="https://ziran-lang.org:8443/docs/start?q=1#top";print(${read});
    link.setAttribute("href","http://git.waozi.xyz/ziran/ziran");print(JSON.stringify(${read}));`
    );
  }
}

export function extraReflection(p: Probes) {
  const { run, group } = browserProbes(p);
  const el = `const e=document.createElement('div');`;
  group("ElementContentEditable", el, {
    contentEditable: `
      print(e.contentEditable);
      e.contentEditable='TrUe';
      print(e.contentEditable,e.getAttribute('contenteditable'));
      e.contentEditable='INHERIT';
      print(e.contentEditable,e.hasAttribute('contenteditable'));
      e.setAttribute('contenteditable','plaintext-only');
      print(e.contentEditable);
      try { e.contentEditable='bad'; } catch(err) {
        const problem=err as DOMException;
        print(problem.name,problem.code,err instanceof SyntaxError,e.contentEditable);
      }`,
    isContentEditable: `
      const a=document.createElement('span');
      e.append(a);
      document.body.append(e);
      print(a.isContentEditable);
      e.setAttribute('contenteditable','');
      print(a.isContentEditable);
      a.setAttribute('contenteditable','false');
      print(a.isContentEditable);
      a.removeAttribute('contenteditable');
      print(a.isContentEditable);`,
    enterKeyHint: `
      print(e.enterKeyHint==='');
      e.enterKeyHint='Go';
      print(e.getAttribute('enterkeyhint'),e.enterKeyHint);
      e.setAttribute('enterkeyhint','invalid');
      print(e.enterKeyHint==='');`,
    inputMode: `
      print(e.inputMode==='');
      e.inputMode='TeL';
      print(e.getAttribute('inputmode'),e.inputMode);
      e.setAttribute('inputmode','email');
      print(e.inputMode);
      e.inputMode='bad';
      print(e.inputMode==='');`
  });
  for (const [kind, tag] of [
    ["Anchor", "a"],
    ["Script", "script"],
    ["Title", "title"]
  ]) {
    run(
      "HTML" + kind + "Element.text",
      `
        const e=document.createElement('${tag}');
        e.append('one');
        const span=document.createElement('span');
        span.textContent='two';
        e.append(span);
        e.append('three');
        print(e.text);
        e.text='new';
        print(e.textContent,e.childNodes.length,e.hasAttribute('text'));
        e.text=null as unknown as string;
        print(JSON.stringify(e.text));`
    );
  }
  group("PopoverTargetAttributes", `const b=document.createElement('button');`, {
    popoverTargetAction: `
      print(b.popoverTargetAction);
      b.popoverTargetAction='hide';
      print(b.getAttribute('popovertargetaction'));
      b.setAttribute('popovertargetaction','SHOW');
      print(b.popoverTargetAction);
      b.setAttribute('popovertargetaction','unknown');
      print(b.popoverTargetAction);`,
    popoverTargetElement: `
      const target=document.createElement('div');
      target.id='p';
      target.popover='auto';
      document.body.append(b,target);
      b.setAttribute('popovertarget','p');
      print(b.popoverTargetElement===target);
      target.remove();
      print(b.popoverTargetElement);
      document.body.append(target);
      print(b.popoverTargetElement===target);`
  });
  run(
    "HTMLLinkElement.disabled",
    `
      const e=document.createElement('link');
      print(e.disabled);
      e.disabled=true;
      print(e.hasAttribute('disabled'),e.disabled);
      e.removeAttribute('disabled');
      print(e.disabled);`
  );
  run(
    "HTMLStyleElement.disabled",
    `
      const e=document.createElement('style');
      e.textContent='p{color:red}';
      document.head.append(e);
      print(e.disabled);
      e.disabled=true;
      print(e.sheet!.disabled,e.hasAttribute('disabled'));
      e.sheet!.disabled=false;
      print(e.disabled);`
  );
  for (const name of ["width", "height"]) {
    run(
      "HTMLInputElement." + name,
      `
        const e=document.createElement('input');
        e.type='image';
        e.${name}=123;
        print(e.${name},e.getAttribute('${name}'));
        e.setAttribute('${name}','42');
        print(e.${name});
        e.removeAttribute('${name}');
        print(e.${name});`
    );
  }
  for (const [kind, tag, key, attr] of [
    ["Body", "body", "background", "background"],
    ["Object", "object", "codeBase", "codebase"],
    ["Image", "img", "lowsrc", "lowsrc"]
  ]) {
    run(
      "HTML" + kind + "Element." + key,
      `
        const e=document.createElement('${tag}');
        print(e.${key}==='');
        e.${key}='https://example.org/f';
        print(e.getAttribute('${attr}'),e.${key});
        e.setAttribute('${attr}','https://example.org/f/../g');
        print(e.${key});
        e.removeAttribute('${attr}');
        print(e.${key}==='');`
    );
  }
  run(
    "HTMLScriptElement.async",
    `
      const e=document.createElement('script');
      print(e.async,e.hasAttribute('async'));
      e.async=false;
      print(e.async,e.hasAttribute('async'));
      e.setAttribute('async','false');
      print(e.async);
      e.removeAttribute('async');
      print(e.async);
      const d=document.createElement('div');
      d.innerHTML='<script></script>';
      print((d.firstChild as HTMLScriptElement).async);
      const f=document.createElement('script');
      f.setAttribute('async','');
      f.removeAttribute('async');
      print(f.async);
      print((e.cloneNode() as HTMLScriptElement).async,
          (document.createElement('script').cloneNode() as HTMLScriptElement).async,
          (d.firstChild!.cloneNode() as HTMLScriptElement).async);
      const n=document.createElementNS('http://www.w3.org/1999/xhtml','script');
      print((n as HTMLScriptElement).async);`
  );
  run(
    "HTMLScriptElement.supports",
    `
      for(const type of ['classic','module','importmap','speculationrules','CLASSIC','unknown'])print(type,HTMLScriptElement.supports(type));`
  );
}
