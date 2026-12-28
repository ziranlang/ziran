import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

// Signaling values and events can be checked without opening a connection.
export function rtcValues(p: Probes) {
  const { run } = browserProbes(p);
  const base = `const C=window.RTCIceCandidate;const udp='candidate:42 1 udp 2113937151 192.0.2.1 9012 typ host generation 0';const tcp='a=candidate:021 2 TCP 1234 2001:db8:0:0:0:0:0:1 9 typ srflx raddr 192.0.2.2 rport 456 tcptype active';const a=new C({candidate:udp,sdpMid:'audio',usernameFragment:'uf',sdpMLineIndex:2});const b=new C({candidate:tcp,sdpMLineIndex:0});const empty=new C({sdpMid:'e'});`;
  run(
    "RTCIceCandidate",
    base +
      `print(a instanceof C,Object.prototype.toString.call(a));try{new C({candidate:udp});}catch(e){print((e as Error).name);}try{Reflect.apply(C,null,[{sdpMid:'x'}]);}catch(e){print((e as Error).name);}`
  );
  run(
    "RTCIceCandidate.prototype",
    base +
      `print(Object.getPrototypeOf(a)===C.prototype,C.prototype.constructor===C);try{C.prototype.toJSON.call({});}catch(e){print((e as Error).name);}`
  );
  for (const key of [
    "candidate",
    "sdpMid",
    "sdpMLineIndex",
    "usernameFragment",
    "address",
    "component",
    "foundation",
    "port",
    "priority",
    "protocol",
    "relatedAddress",
    "relatedPort",
    "tcpType",
    "type"
  ]) {
    const edges =
      key === "priority" || key === "port" || key === "address"
        ? `for(const candidate of ['candidate:a 1 UDP 4294967295 ::1 65535 typ host','candidate:b 1 udp 4294967296 ip 9 typ host','candidate:c 1 udp 3 ip 65536 typ host','candidate:d 1 udp 3 ip 12 typ host\\r\\nextra']){print(new C({candidate,sdpMid:'a'}).${key});}`
        : "";
    run(
      "RTCIceCandidate." + key,
      base +
        `const invalid=new C({candidate:'invalid',sdpMid:'data'});print(a.${key},b.${key},empty.${key},invalid.${key},Reflect.set(a,'${key}',8));` +
        edges
    );
  }
  run(
    "RTCIceCandidate.toJSON",
    base +
      `print(JSON.stringify(a.toJSON()),JSON.stringify(b.toJSON()),JSON.stringify(empty.toJSON()));const copy=a.toJSON();copy.sdpMid='changed';print(a.sdpMid,a.toJSON()!==copy);`
  );
  for (const [key, value] of Object.entries({
    candidate: "udp",
    sdpMid: `'mid'`,
    sdpMLineIndex: "65539",
    usernameFragment: `'frag'`
  })) {
    run(
      "RTCIceCandidateInit." + key,
      base +
        `const opts:RTCIceCandidateInit={${key === "sdpMid" ? "sdpMLineIndex:1" : "sdpMid:'d'"},${key}:${value}};const result=new C(opts);print(result.${key},result.toJSON().${key});`
    );
  }
  const ev =
    base +
    `const E=window.RTCPeerConnectionIceEvent;const evt=new E('icecandidate',{candidate:a,bubbles:true});`;
  run(
    "RTCPeerConnectionIceEvent",
    ev +
      `print(evt instanceof E,evt instanceof window.Event,evt.type,evt.bubbles);try{new E('test',{candidate:{} as any});}catch(e){print((e as Error).name);}`
  );
  run(
    "RTCPeerConnectionIceEvent.prototype",
    ev +
      `print(Object.getPrototypeOf(evt)===E.prototype,Object.getPrototypeOf(E.prototype)===window.Event.prototype);`
  );
  run(
    "RTCPeerConnectionIceEvent.candidate",
    ev +
      `print(evt.candidate===a,new E('test').candidate,new E('test',{candidate:null}).candidate);`
  );
  run(
    "RTCPeerConnectionIceEventInit.candidate",
    ev +
      `const init:RTCPeerConnectionIceEventInit={candidate:b};const other=new E('test',init);init.candidate=a;print(other.candidate===b,other.candidate?.foundation);try{new E('test',{candidate:Object.create(C.prototype)});}catch(e){print((e as Error).name);}`
  );
  const s = `const D=window.RTCSessionDescription;const d=new D({type:'offer',sdp:'v=0\\r\\n'});`;
  run(
    "RTCSessionDescription",
    s +
      `print(d instanceof D,Object.prototype.toString.call(d));try{new D({type:'bad' as any});}catch(e){print((e as Error).name);}try{Reflect.apply(D,null,[{}]);}catch(e){print((e as Error).name);}`
  );
  run(
    "RTCSessionDescription.prototype",
    s +
      `print(Object.getPrototypeOf(d)===D.prototype,D.prototype.constructor===D);try{D.prototype.toJSON.call({});}catch(e){print((e as Error).name);}`
  );
  run(
    "RTCSessionDescription.type",
    s +
      `print(d.type,new D({} as RTCSessionDescriptionInit).type);for(const t of ['answer','pranswer','rollback','invalid',null]){try{(d as any).type=t;print(d.type);}catch(e){print((e as Error).name,d.type);}}`
  );
  run(
    "RTCSessionDescription.sdp",
    s +
      `print(JSON.stringify(d.sdp),new D({} as RTCSessionDescriptionInit).sdp==='');(d as any).sdp=42;print(typeof d.sdp,d.sdp);(d as any).sdp=null;print(d.sdp);`
  );
  run(
    "RTCSessionDescription.toJSON",
    s +
      `const j=d.toJSON();print(JSON.stringify(j),j!==d.toJSON(),JSON.stringify(new D({} as RTCSessionDescriptionInit).toJSON()));`
  );
  for (const key of ["sdp", "type"]) {
    run(
      "RTCSessionDescriptionInit." + key,
      s +
        `const init:RTCSessionDescriptionInit={type:'answer',sdp:'custom'};const item=new D(init);init.${key}=${key === "sdp" ? "'changed'" : "'rollback'"};print(item.${key},item.toJSON().${key});`
    );
  }
}

export function rtcErrors(p: Probes) {
  const { run } = browserProbes(p);
  const base = `const C=window.RTCError;const e=new C({errorDetail:'sdp-syntax-error',sdpLineNumber:-7,httpRequestStatusCode:409,sctpCauseCode:5,receivedAlert:65536,sentAlert:4},'bad');const empty=new C({errorDetail:'data-channel-failure'});`;
  run(
    "RTCError",
    base +
      `print(e instanceof C,e instanceof window.DOMException,e instanceof Error,e.name,e.message,e.code,String(e),empty.message==='');for(const attrs of [{},{errorDetail:'invalid'},{errorDetail:'dtls-failure'},{errorDetail:'hardware-encoder-error'},{errorDetail:'hardware-encoder-not-available'},{errorDetail:'fingerprint-failure'},{errorDetail:'sctp-failure'}]){try{print(new C(attrs as RTCErrorInit).errorDetail);}catch(err){print((err as Error).name);}}try{Reflect.apply(C,null,[{errorDetail:'dtls-failure'}]);}catch(err){print((err as Error).name);}`
  );
  run(
    "RTCError.prototype",
    base +
      `print(Object.getPrototypeOf(C.prototype)===window.DOMException.prototype,Object.getPrototypeOf(C)===window.DOMException,Object.getPrototypeOf(e)===C.prototype,Object.prototype.toString.call(e));try{Object.getOwnPropertyDescriptor(C.prototype,'errorDetail')!.get!.call(new window.DOMException());}catch(err){print((err as Error).name);}`
  );
  for (const key of [
    "errorDetail",
    "receivedAlert",
    "sctpCauseCode",
    "sdpLineNumber",
    "sentAlert"
  ]) {
    run(
      "RTCError." + key,
      base + `print(e.${key},empty.${key},Reflect.set(e,'${key}',42));`
    );
  }
  run(
    "RTCErrorInit.errorDetail",
    base +
      `const init:RTCErrorInit={errorDetail:'dtls-failure'};const other=new C(init);init.errorDetail='sctp-failure';print(other.errorDetail,init.errorDetail);`
  );
  for (const key of [
    "httpRequestStatusCode",
    "receivedAlert",
    "sctpCauseCode",
    "sdpLineNumber",
    "sentAlert"
  ]) {
    run(
      "RTCErrorInit." + key,
      base +
        `for(const value of [undefined,null,4294967295,4294967298,-3.7,NaN]){const init:RTCErrorInit={errorDetail:'sctp-failure',${key}:value as number};const item=new C(init);print((item as any).${key});}`
    );
  }
  const ev =
    base +
    `const E=window.RTCErrorEvent;const evt=new E('error',{error:e,bubbles:true});`;
  run(
    "RTCErrorEvent",
    ev +
      `print(evt instanceof E,evt instanceof window.Event,evt.type,evt.bubbles);for(const error of [null,undefined,new window.DOMException(),Object.create(C.prototype)]){try{new E('error',{error} as any);print('accepted');}catch(err){print((err as Error).name);}}`
  );
  run(
    "RTCErrorEvent.prototype",
    ev +
      `print(Object.getPrototypeOf(evt)===E.prototype,Object.getPrototypeOf(E.prototype)===window.Event.prototype);`
  );
  run(
    "RTCErrorEvent.error",
    ev + `print(evt.error===e,evt.error.errorDetail,Reflect.set(evt,'error',empty));`
  );
  run(
    "RTCErrorEventInit.error",
    ev +
      `const init:RTCErrorEventInit={error:empty};const second=new E('error',init);init.error=e;print(second.error===empty,second.error.name);`
  );
}
