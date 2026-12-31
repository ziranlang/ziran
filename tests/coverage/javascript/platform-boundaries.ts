import type { secureBrowser } from "./secure-browser.ts";
// The iframe permissions policy denies both operations in this frame.
const policy = `const frame=window.document.createElement('iframe');frame.allow="clipboard-read 'none'; clipboard-write 'none'";window.document.body.appendChild(frame);try{const child=frame.contentWindow as Window & typeof globalThis;const clipboard:Clipboard=child.navigator.clipboard;`;
const denied = `try{await result;throw Error('Clipboard policy was not enforced');}catch(e){if(!(e instanceof child.DOMException))throw e;print(e.name);}}finally{frame.remove();}`;

export function platformBoundaries({ group, run }: ReturnType<typeof secureBrowser>) {
  group(
    "Clipboard",
    policy,
    {
      read: `const result=clipboard.read();`,
      readText: `const result=clipboard.readText();`,
      write: `const item=new child.ClipboardItem({'text/plain':new child.Blob(['local'],{type:'text/plain'})});const result=clipboard.write([item]);`,
      writeText: `const result=clipboard.writeText('local');`
    },
    denied
  );
  run(
    "CredentialsContainer.preventSilentAccess",
    `const creds=window.parent.navigator.credentials;const result=creds.preventSilentAccess();try{print(typeof result.then,await result===undefined);}catch(e){print((e as Error).name);}`
  );
  run(
    "NavigatorContentUtils.registerProtocolHandler",
    `const nav=window.parent.navigator;print(typeof nav.registerProtocolHandler);try{nav.registerProtocolHandler('not allowed',window.origin+'/?value=%s');}catch(e){print((e as Error).name);}`
  );
  run(
    "PushManager.supportedContentEncodings",
    `const encodings=window.PushManager.supportedContentEncodings;print(Array.isArray(encodings),encodings.includes('aes128gcm'),encodings.length>0);`
  );
  run(
    "DigitalCredential.userAgentAllowsProtocol",
    `print(window.DigitalCredential.userAgentAllowsProtocol('unknown'),window.DigitalCredential.userAgentAllowsProtocol('openid4vp'));`
  );
  run(
    "PointerEvent.getCoalescedEvents",
    `const event=new window.PointerEvent('pointermove',{clientX:2});const list=event.getCoalescedEvents();print(Array.isArray(list),list.length,list!==event.getCoalescedEvents());`
  );
  run(
    "HTMLTemplateElement.shadowRootCustomElementRegistry",
    `const template=window.document.createElement('template');print(template.shadowRootCustomElementRegistry==='');template.shadowRootCustomElementRegistry='scoped';print(template.getAttribute('shadowrootcustomelementregistry'),template.shadowRootCustomElementRegistry);template.removeAttribute('shadowrootcustomelementregistry');print(template.shadowRootCustomElementRegistry==='');`
  );
}
