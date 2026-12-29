import type { secureBrowser } from "./secure-browser.ts";

const nav = `const nav=window.navigator;`;

export function secureCapabilities({ group, run }: ReturnType<typeof secureBrowser>) {
  group("Navigator", nav, {
    login: `print(nav.login===window.navigator.login,nav.login instanceof window.NavigatorLogin);`,
    requestMIDIAccess: `const pending=nav.requestMIDIAccess({sysex:false});try{const access=await pending;print(access instanceof window.MIDIAccess,access.sysexEnabled);}catch(e){print((e as Error).name);}`
  });
  group("NavigatorLogin", nav + `const login=nav.login;`, {
    "": `print(login instanceof window.NavigatorLogin,typeof login.setStatus);`,
    prototype: `print(Object.getPrototypeOf(login)===window.NavigatorLogin.prototype,login.constructor===window.NavigatorLogin);`,
    setStatus: `const pending=login.setStatus('logged-out');print(pending instanceof window.Promise,await pending===undefined);`
  });
  group("NavigatorBadge", nav, {
    clearAppBadge: `print(await nav.clearAppBadge()===undefined);`,
    setAppBadge: `try{print(await nav.setAppBadge(3)===undefined);}finally{await nav.clearAppBadge();}`
  });
  const event = `const bytes=new Uint8Array([144,60,100]);const event=new window.MIDIMessageEvent('midimessage',{data:bytes});`;
  group("MIDIMessageEvent", event, {
    "": `print(event instanceof window.MIDIMessageEvent,event.type);`,
    prototype: `print(Object.getPrototypeOf(event)===window.MIDIMessageEvent.prototype,event instanceof window.Event);`,
    data: `print(event.data!.join(','),event.data===bytes);`
  });
  run(
    "MIDIMessageEventInit.data",
    event + `bytes[1]=64;print(event.data![1],event.data!.length);`
  );
  group(
    "MIDIConnectionEvent",
    `const event=new window.MIDIConnectionEvent('statechange');`,
    {
      "": `print(event instanceof window.MIDIConnectionEvent,event.type);`,
      prototype: `print(Object.getPrototypeOf(event)===window.MIDIConnectionEvent.prototype,event instanceof window.Event);`,
      port: `print(event.port===null);`
    }
  );
  run(
    "MIDIConnectionEventInit.port",
    `let reads=0;const event=new window.MIDIConnectionEvent('statechange',{get port(){reads++;return undefined;}});print(reads,event.port===null);`
  );
  for (const field of ["sysex"]) {
    run(
      "MIDIOptions." + field,
      nav +
        `let reads=0;const pending=nav.requestMIDIAccess({get ${field}(){reads++;return false;}});try{const access=await pending;print(reads,access.sysexEnabled);}catch(e){print(reads,(e as Error).name);}`
    );
  }
}
