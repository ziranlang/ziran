import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

export function documentStreams(p: Probes) {
  const { run, group } = browserProbes(p);
  // Use a fresh document so replacing its parser input cannot erase the fixture.
  const detached = `const d=document.implementation.createHTMLDocument('old');`;
  group("Document", detached, {
    open: `const old=d.body;print(d.open()===d,old.isConnected,d.documentElement===null);d.write('<p>new</p>');d.close();print(d.body.textContent);`,
    write: `d.open();d.write('<p>red &am');d.write('p; ', 'blue</p>');d.close();print(d.querySelector('p')!.textContent);`,
    writeln: `d.open();d.write('<pre>start');d.writeln('a','b');d.writeln('c');d.write('</pre>');d.close();print(JSON.stringify(d.querySelector('pre')!.textContent));`,
    close: `d.open();d.write('<title>new</title><b>one');print(d.close(),d.title,d.body.textContent);const b=d.body;d.close();print(d.body===b);`,
    clear: `const old=d.body;d.body.textContent='saved';print(d.clear(),d.body===old,d.body.textContent);`,
    referrer: `print(d.referrer,typeof document.referrer);`,
    domain: `print(d.domain==='',typeof document.domain);`,
    hasFocus: `print(d.hasFocus(),typeof document.hasFocus());`,
    lastModified: `print(/^\\d{2}\\/\\d{2}\\/\\d{4} \\d{2}:\\d{2}:\\d{2}$/.test(d.lastModified));`,
    rootElement: `print(d.rootElement,document.rootElement);`,
    fullscreen: `print(d.fullscreen,document.fullscreen);`,
    pictureInPictureEnabled: `print(d.pictureInPictureEnabled,typeof document.pictureInPictureEnabled);`
  });
  for (const [name, attr] of Object.entries({
    alinkColor: "alink",
    bgColor: "bgcolor",
    fgColor: "text",
    linkColor: "link",
    vlinkColor: "vlink"
  })) {
    run(
      "Document." + name,
      detached +
        `d.${name}='#112233';print(d.body.getAttribute('${attr}'));d.body.setAttribute('${attr}','red');print(d.${name});d.body.removeAttribute('${attr}');print(d.${name}==='');`
    );
  }
  for (const key of ["captureEvents", "releaseEvents"]) {
    run(
      "Document." + key,
      `let calls=0;document.addEventListener('sample',()=>calls++);print(document.${key}());document.dispatchEvent(new Event('sample'));print(calls);`
    );
  }
  for (const key of [
    "queryCommandEnabled",
    "queryCommandIndeterm",
    "queryCommandState",
    "queryCommandSupported",
    "execCommand"
  ]) {
    run(
      "Document." + key,
      `const before=document.body.innerHTML;print(document.${key}('no-such-command'),before===document.body.innerHTML);`
    );
  }
  group("DocumentOrShadowRoot", `const root:DocumentOrShadowRoot=document;`, {
    activeElement: `const input=document.createElement('input');document.body.appendChild(input);input.focus();print(root.activeElement===input);input.blur();print(root.activeElement===document.body);`,
    styleSheets: `const sheets=root.styleSheets;const style=document.createElement('style');style.textContent='p {color:red}';document.head.appendChild(style);print(sheets.length,sheets[0]===style.sheet);style.remove();print(sheets.length);`,
    pointerLockElement: `print(root.pointerLockElement,document.implementation.createHTMLDocument().pointerLockElement);`,
    pictureInPictureElement: `print(root.pictureInPictureElement,document.implementation.createHTMLDocument().pictureInPictureElement);`,
    fullscreenElement: `print(root.fullscreenElement,document.implementation.createHTMLDocument().fullscreenElement);`
  });
  run(
    "ParentNode.moveBefore",
    `const parent=document.createElement('p');parent.innerHTML='<b>A</b><i>B</i><u>C</u>';document.body.appendChild(parent);const last=parent.lastChild!;parent.moveBefore(last,parent.firstChild);print(parent.textContent,last===parent.firstChild);parent.moveBefore(last,null);print(parent.textContent);`
  );
  run(
    "HTMLFormElement.requestSubmit",
    `const form=document.createElement('form');const button=document.createElement('button');const control=document.createElement('input');control.required=true;form.append(control,button);document.body.appendChild(form);let submits=0;form.addEventListener('submit',e=>{e.preventDefault();submits++;print(e.submitter===button,e.cancelable);});form.requestSubmit(button);print(submits);control.value='ok';form.requestSubmit(button);print(submits);try{form.requestSubmit(control);}catch(e){print((e as Error).name);}`
  );
  documentHosts(p);
}

function documentHosts(p: Probes) {
  const { run } = browserProbes(p);
  run(
    "HTMLFrameElement.src",
    `const f=document.createElement('frame');print(f.src==='');
    f.src='https://ziran-lang.org/a/../b';print(f.getAttribute('src'),f.src);
    f.removeAttribute('src');print(f.src==='');`
  );
  run(
    "Document.queryCommandValue",
    `
    print(JSON.stringify(document.queryCommandValue('no-such-command')));
    try{Reflect.apply(document.queryCommandValue,document,[])}catch(e){print((e as Error).name)}
    const xml=new DOMParser().parseFromString('<r/>','application/xml');
    try{print(xml.queryCommandValue('formatBlock'))}catch(e){print((e as Error).name)}`
  );
  // The detached document has no browsing context and must not persist cookies.
  run(
    "Document.cookie",
    `const d=document.implementation.createHTMLDocument();print(JSON.stringify(d.cookie));d.cookie='test=one';print(JSON.stringify(d.cookie));`
  );
  for (const name of ["Document.exitFullscreen", "Element.requestFullscreen"]) {
    const op =
      name === "Document.exitFullscreen"
        ? "document.exitFullscreen()"
        : "document.createElement('div').requestFullscreen()";
    run(
      name,
      `const p=${op};print(p instanceof Promise);
      try{await p;print('resolved')}catch(e){print(e instanceof TypeError,(e as Error).name,document.fullscreenElement)}`,
      true
    );
  }
  run(
    "DocumentOrShadowRoot.adoptedStyleSheets",
    `
    const el=document.createElement('div');document.body.append(el);
    const root=el.attachShadow({mode:'open'});const sheet=new CSSStyleSheet();sheet.replaceSync('span {color:red}');
    document.adoptedStyleSheets=[sheet];root.adoptedStyleSheets=[sheet];
    print(document.adoptedStyleSheets.length,root.adoptedStyleSheets[0]===sheet,root.adoptedStyleSheets!==document.adoptedStyleSheets);
    document.adoptedStyleSheets=[];print(document.adoptedStyleSheets.length,root.adoptedStyleSheets.length);
    try{root.adoptedStyleSheets=[{} as CSSStyleSheet]}catch(e){print((e as Error).name)}`
  );
  const hit = `const root:DocumentOrShadowRoot=document;const el=document.createElement('div');
    el.style.cssText='position:fixed;left:0;top:0;width:100px;height:100px;z-index:100';document.body.append(el);`;
  run(
    "DocumentOrShadowRoot.elementFromPoint",
    hit + `print(root.elementFromPoint(5,5)===el,root.elementFromPoint(-1,-1));`
  );
  run(
    "DocumentOrShadowRoot.elementsFromPoint",
    hit +
      `print(root.elementsFromPoint(5,5)[0]===el,root.elementsFromPoint(-1,-1).length);`
  );
  for (const key of ["contentDocument", "contentWindow"]) {
    run(
      "HTMLFrameElement." + key,
      `const a=document.createElement('frame');print(a.${key});document.body.appendChild(a);
      print(a.${key}!==null,a.contentWindow?.document===a.contentDocument,a.contentWindow?.frameElement===a);
      a.remove();print(a.${key});`
    );
  }
  run(
    "WindowOrWorkerGlobalScope.createImageBitmap",
    `
    const w:WindowOrWorkerGlobalScope=window;const pixels=new ImageData(2,1);
    pixels.data.set([1,2,3,255,4,5,6,255]);const b=await w.createImageBitmap(pixels);pixels.data.fill(0);
    const c=document.createElement('canvas').getContext('2d')!;c.drawImage(b,0,0);
    print(b.width,b.height,c.getImageData(0,0,2,1).data.join(','));b.close();print(b.width,b.height);`,
    true
  );
}
