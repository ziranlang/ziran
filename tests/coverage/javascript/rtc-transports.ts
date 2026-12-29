import type { browserProbes } from "./browser.ts";
import { negotiate, withPeers } from "./rtc-negotiation.ts";

const cert = `const algorithm={name:'ECDSA',namedCurve:'P-256'};const cert=await window.RTCPeerConnection.generateCertificate(algorithm);`;
const peers = `const a=new window.RTCPeerConnection({iceServers:[]}),b=new window.RTCPeerConnection({iceServers:[]});`;
const gather = `const wait=()=>new Promise<void>(resolve=>window.setTimeout(resolve,25));const gather=async(p:RTCPeerConnection)=>{await p.setLocalDescription();for(let i=0;i<160&&p.iceGatheringState!=='complete';i++)await wait();return p.localDescription!;};await b.setRemoteDescription(await gather(a));await a.setRemoteDescription(await gather(b));`;
const connected =
  `const channel=a.createDataChannel('local');` +
  negotiate +
  `for(let i=0;i<160&&channel.readyState!=='open';i++)await wait();if(channel.readyState!=='open')throw Error('channel did not open');const sctp=a.sctp!,dtls=sctp.transport,ice=dtls.iceTransport;`;

export function rtcTransports({ run }: ReturnType<typeof browserProbes>) {
  for (const [name, body] of Object.entries({
    "RTCPeerConnection.generateCertificate": `const pc=new window.RTCPeerConnection({certificates:[cert],iceServers:[]});try{print(pc.getConfiguration().certificates![0].getFingerprints()[0].value===cert.getFingerprints()[0].value);}finally{pc.close();}`,
    RTCCertificate: `print(cert instanceof window.RTCCertificate,Object.prototype.toString.call(cert));`,
    "RTCCertificate.prototype": `print(Object.getPrototypeOf(cert)===window.RTCCertificate.prototype,cert.constructor===window.RTCCertificate);`,
    "RTCCertificate.expires": `print(cert.expires>Date.now(),Reflect.set(cert,'expires',0),Number.isFinite(cert.expires));`,
    "RTCCertificate.getFingerprints": `const f=cert.getFingerprints();print(f.length>0,f!==cert.getFingerprints(),f[0].value===cert.getFingerprints()[0].value);`,
    "RTCDtlsFingerprint.algorithm": `print(cert.getFingerprints()[0].algorithm);`,
    "RTCDtlsFingerprint.value": `const f=cert.getFingerprints()[0];print(f.value!.split(':').length,/^[0-9a-f:]+$/i.test(f.value!));`
  })) {
    run(name, cert + body, true);
  }
  run(
    "RTCCertificateExpiration.expires",
    `const algorithm={name:'ECDSA',namedCurve:'P-256',expires:600000};const before=Date.now();const c=await window.RTCPeerConnection.generateCertificate(algorithm);print(c.expires>before+590000,c.expires<=Date.now()+600000);`,
    true
  );
  const local = (name: string, body: string) =>
    run(name, peers + `try{` + body + `}finally{a.close();b.close();}`, true);
  for (const key of ["sdp", "type"]) {
    local(
      "RTCLocalSessionDescriptionInit." + key,
      `a.createDataChannel('local');const offer=await a.createOffer();let read=false;await a.setLocalDescription({${key === "type" ? `get type(){read=true;return offer.type;},sdp:offer.sdp` : `type:offer.type,get sdp(){read=true;return offer.sdp;}`}});print(read,a.signalingState,a.localDescription!.sdp.includes('m=application'));`
    );
  }
  local(
    "RTCOfferOptions.iceRestart",
    `a.createDataChannel('local');await a.setLocalDescription();const old=a.localDescription!.sdp.match(/a=ice-ufrag:(\\S+)/)![1];const next=await a.createOffer({iceRestart:true});print(!next.sdp!.includes('a=ice-ufrag:'+old));`
  );
  for (const [name, check] of Object.entries({
    "RTCRtcpParameters.cname": `print(p.rtcp!.cname!.length>0,a.localDescription!.sdp.includes('cname:'+p.rtcp!.cname));`,
    "RTCRtcpParameters.reducedSize": `print(p.rtcp!.reducedSize,a.localDescription!.sdp.includes('a=rtcp-rsize'));`,
    "RTCRtpCodecParameters.payloadType": `print(p.codecs.length>0,p.codecs.every(c=>a.localDescription!.sdp.includes('a=rtpmap:'+c.payloadType+' ')));`,
    "RTCRtpHeaderExtensionParameters.id": `print(p.headerExtensions.length>0,p.headerExtensions.every(h=>a.localDescription!.sdp.includes('a=extmap:'+h.id+' ')));`,
    "RTCRtpHeaderExtensionParameters.uri": `print(p.headerExtensions.length>0,p.headerExtensions.every(h=>a.localDescription!.sdp.includes(h.uri)));`,
    "RTCRtpHeaderExtensionParameters.encrypted": `print(p.headerExtensions.length>0,p.headerExtensions.every(h=>h.encrypted===false));`,
    "RTCRtpSendParameters.degradationPreference": `p.degradationPreference='maintain-framerate';await tr.sender.setParameters(p);print(tr.sender.getParameters().degradationPreference);`
  })) {
    local(
      name,
      `const tr=a.addTransceiver('video');b.addTransceiver('video');` +
        gather +
        `const p=tr.sender.getParameters();` +
        check
    );
  }
  const live = (name: string, body: string) =>
    run(
      name,
      withPeers(peers + `try{` + connected + body + `}finally{a.close();b.close();}`),
      true
    );
  for (const [owner, obj, events] of [
    ["RTCSctpTransport", "sctp", ["statechange"]],
    ["RTCDtlsTransport", "dtls", ["statechange", "error"]],
    [
      "RTCIceTransport",
      "ice",
      ["statechange", "gatheringstatechange", "selectedcandidatepairchange"]
    ]
  ] as const) {
    live(
      owner,
      `print(${obj} instanceof window.${owner},Object.prototype.toString.call(${obj}));`
    );
    live(
      owner + ".prototype",
      `print(Object.getPrototypeOf(${obj})===window.${owner}.prototype,${obj}.constructor===window.${owner});`
    );
    live(
      owner + ".state",
      `const state=${obj}.state;print(['connected','completed'].includes(state),Reflect.set(${obj},'state','new'),${obj}.state===state);`
    );
    for (const op of ["addEventListener", "removeEventListener"]) {
      live(
        owner + "." + op,
        `let calls=0;const f=()=>calls++;${obj}.addEventListener('statechange',f,${op === "addEventListener" ? "{once:true}" : "false"});${obj}.dispatchEvent(new Event('statechange'));${op === "removeEventListener" ? `${obj}.removeEventListener('statechange',f);` : ""}${obj}.dispatchEvent(new Event('statechange'));print(calls);`
      );
    }
    for (const event of events) {
      const ev =
        event === "error"
          ? `new window.RTCErrorEvent('error',{error:new window.RTCError({errorDetail:'dtls-failure'})})`
          : `new Event('${event}')`;
      live(
        owner + ".on" + event,
        `let count=0;${obj}.on${event}=e=>{if(e.target===${obj})count++;};${obj}.dispatchEvent(${ev});${obj}.on${event}=null;${obj}.dispatchEvent(${ev});print(count);`
      );
      live(
        owner + "EventMap." + event,
        `${obj}.addEventListener('${event}',e=>print(e.type,e.currentTarget===${obj},e instanceof Event));${obj}.dispatchEvent(${ev});`
      );
    }
  }
  for (const [name, body] of Object.entries({
    "RTCSctpTransport.transport": `print(sctp.transport instanceof window.RTCDtlsTransport,sctp.transport===dtls);`,
    "RTCSctpTransport.maxChannels": `print(sctp.maxChannels!>0,sctp.maxChannels===b.sctp!.maxChannels);`,
    "RTCSctpTransport.maxMessageSize": `print(sctp.maxMessageSize>0,sctp.maxMessageSize===b.sctp!.maxMessageSize);`,
    "RTCDtlsTransport.iceTransport": `print(ice instanceof window.RTCIceTransport,dtls.iceTransport===ice);`,
    "RTCDtlsTransport.getRemoteCertificates": `const certs=dtls.getRemoteCertificates();print(certs.length>0,certs[0].byteLength>0,new Uint8Array(certs[0])[0]);`,
    "RTCIceTransport.gatheringState": `print(ice.gatheringState,a.iceGatheringState);`,
    "RTCIceTransport.getSelectedCandidatePair": `const pair=ice.getSelectedCandidatePair()!;print(pair.local!==pair.remote,pair.local!.protocol===pair.remote!.protocol);`,
    "RTCIceCandidatePair.local": `const pair=ice.getSelectedCandidatePair()!;print(pair.local instanceof window.RTCIceCandidate,pair.local!.type,pair.local!.port!>0);`,
    // A peer-reflexive candidate can win the race with host-name resolution.
    "RTCIceCandidatePair.remote": `const pair=ice.getSelectedCandidatePair()!;print(pair.remote instanceof window.RTCIceCandidate,['host','prflx'].includes(pair.remote!.type!),pair.remote!.port!>0,pair.remote!.port===b.sctp!.transport.iceTransport.getSelectedCandidatePair()!.local!.port);`
  })) {
    live(name, body);
  }
}
