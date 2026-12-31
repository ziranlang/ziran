import { browserProbes } from "./browser.ts";
import type { Probes } from "../typescript/probes.ts";

type Browser = Pick<ReturnType<typeof browserProbes>, "run" | "group">;
// Examine offers locally. Never apply a local description or start ICE gathering.
const peer = `const pc=new window.RTCPeerConnection({iceServers:[]});`;
const finish = `pc.close();`;
const reject = (body: string) =>
  `try{${body};print('accepted');}catch(err){print((err as Error).name);}`;
const channel = `const ch=pc.createDataChannel('records',{protocol:'text',ordered:false,negotiated:true,id:42,maxRetransmits:3});`;
const transceiver = `const tr=pc.addTransceiver('audio',{direction:'recvonly'});`;
const trackEvent = `const ev=new window.RTCTrackEvent('track',{track:tr.receiver.track,receiver:tr.receiver,transceiver:tr,streams:[stream]});`;
const stream = `const stream=new window.MediaStream([tr.receiver.track]);`;

export function peerConnections(p: Probes) {
  const { run } = browserProbes(p);
  const browser = {
    run: (name: string, body: string, async = false) =>
      run(name, peer + body + finish, async),
    group: (name: string, setup: string, items: Record<string, string>) => {
      for (const [key, body] of Object.entries(items)) {
        run(name + "." + key, peer + setup + body + finish);
      }
    }
  };
  connections(browser);
  channels(browser);
  rtp(browser);
  events(browser);
}

function connections({ run, group }: Browser) {
  run(
    "RTCPeerConnection",
    `print(pc instanceof window.EventTarget,pc.signalingState,pc.connectionState);` +
      reject("new window.RTCPeerConnection({iceCandidatePoolSize:256})")
  );
  group("RTCPeerConnection", "", {
    prototype: `print(Object.getPrototypeOf(pc)===window.RTCPeerConnection.prototype,Object.getPrototypeOf(window.RTCPeerConnection.prototype)===window.EventTarget.prototype);`,
    close: `pc.close();pc.close();print(pc.signalingState,pc.connectionState);${reject("pc.createDataChannel('closed')")}`,
    getConfiguration: `const opts=pc.getConfiguration();opts.iceTransportPolicy='relay';print(pc.getConfiguration().iceTransportPolicy,opts!==pc.getConfiguration(),opts.iceServers!.length);`,
    setConfiguration: `pc.setConfiguration({iceTransportPolicy:'relay'});print(pc.getConfiguration().iceTransportPolicy);${reject("pc.setConfiguration({bundlePolicy:'max-bundle'})")}print(pc.getConfiguration().bundlePolicy);`,
    createDataChannel:
      channel +
      `print(ch instanceof window.RTCDataChannel,ch.label);${reject("pc.createDataChannel('bad',{negotiated:true})")}${reject("pc.createDataChannel('bad',{maxRetransmits:1,maxPacketLifeTime:1})")}`,
    addTransceiver:
      transceiver +
      `print(tr instanceof window.RTCRtpTransceiver,tr.direction,tr.receiver.track.kind);${reject("pc.addTransceiver('invalid')")}`,
    getSenders:
      transceiver +
      `const a=pc.getSenders();print(a.length,a[0]===tr.sender);a.pop();print(pc.getSenders().length);`,
    getReceivers:
      transceiver +
      `const a=pc.getReceivers();print(a.length,a[0]===tr.receiver);a.pop();print(pc.getReceivers().length);`,
    getTransceivers:
      transceiver +
      `print(pc.getTransceivers()[0]===tr);pc.addTransceiver('video');print(pc.getTransceivers().map(x=>x.receiver.track.kind).join());`,
    addTrack:
      transceiver +
      `const t=tr.receiver.track;const sender=pc.addTrack(t);print(sender.track===t,pc.getSenders().includes(sender));${reject("pc.addTrack(t)")}`,
    removeTrack:
      transceiver +
      `const sender=pc.addTrack(tr.receiver.track);pc.removeTrack(sender);print(sender.track,pc.getSenders().includes(sender));pc.removeTrack(sender);print(sender.track);`,
    restartIce: `pc.restartIce();print(pc.iceGatheringState,pc.signalingState);pc.close();${reject("pc.restartIce()")}`
  });
  for (const key of [
    "connectionState",
    "signalingState",
    "iceConnectionState",
    "iceGatheringState"
  ]) {
    run(
      "RTCPeerConnection." + key,
      `print(pc.${key});pc.close();print(pc.${key},Reflect.set(pc,'${key}','new'));`
    );
  }
  for (const key of [
    "canTrickleIceCandidates",
    "currentLocalDescription",
    "currentRemoteDescription",
    "localDescription",
    "pendingLocalDescription",
    "pendingRemoteDescription",
    "remoteDescription",
    "sctp"
  ]) {
    run(
      "RTCPeerConnection." + key,
      `print(pc.${key});pc.createDataChannel('test');const offer=await pc.createOffer();print(offer.type,pc.${key},Reflect.set(pc,'${key}',null));`,
      true
    );
  }
  run(
    "RTCPeerConnection.createOffer",
    transceiver +
      `const offer=await pc.createOffer();print(offer.type,offer.sdp!.includes('m=audio'),offer.sdp!.includes('a=recvonly'),pc.signalingState);pc.close();` +
      reject("await pc.createOffer()"),
    true
  );
  for (const [method, args] of [
    ["createAnswer", ""],
    [
      "addIceCandidate",
      "{candidate:'candidate:1 1 udp 100 192.0.2.1 9000 typ host',sdpMid:'0'}"
    ],
    ["setLocalDescription", "{type:'answer',sdp:'invalid'}"],
    ["setRemoteDescription", "{type:'offer',sdp:'invalid'}"]
  ]) {
    run(
      "RTCPeerConnection." + method,
      reject(`await pc.${method}(${args})`) +
        `print(pc.signalingState,pc.iceGatheringState);`,
      true
    );
  }
  for (const key of ["offerToReceiveAudio", "offerToReceiveVideo"]) {
    run(
      "RTCOfferOptions." + key,
      `const opts:RTCOfferOptions={${key}:true};const offer=await pc.createOffer(opts);print(offer.sdp!.includes('m=audio'),offer.sdp!.includes('m=video'));`,
      true
    );
  }
  for (const [key, value] of Object.entries({
    iceTransportPolicy: "'relay'",
    bundlePolicy: "'max-bundle'",
    rtcpMuxPolicy: "'require'",
    iceCandidatePoolSize: 0,
    iceServers: "[]",
    certificates: "[]"
  })) {
    const list = key === "iceServers" || key === "certificates";
    run(
      "RTCConfiguration." + key,
      `const opts:RTCConfiguration={${key}:${value}};const other=new window.RTCPeerConnection(opts);const copy=other.getConfiguration();print(copy.${key}${list ? "!.length" : ""},copy.${key}===opts.${key});other.close();` +
        (key === "iceCandidatePoolSize"
          ? reject("new window.RTCPeerConnection({iceCandidatePoolSize:-1})")
          : "")
    );
  }
  for (const key of ["urls", "username", "credential"]) {
    run(
      "RTCIceServer." + key,
      `const opts:RTCIceServer={urls:['turn:relay.invalid:3478'],username:'test',credential:'example'};pc.setConfiguration({iceServers:[opts]});const saved=pc.getConfiguration().iceServers![0];print(JSON.stringify(saved.${key}),saved!==opts,pc.iceGatheringState);`
    );
  }
}

function channels({ run, group }: Browser) {
  run(
    "RTCDataChannel",
    channel +
      `print(ch instanceof window.EventTarget,Object.prototype.toString.call(ch));` +
      reject("Reflect.construct(window.RTCDataChannel,[])")
  );
  group("RTCDataChannel", channel, {
    prototype: `print(Object.getPrototypeOf(ch)===window.RTCDataChannel.prototype,Object.getPrototypeOf(window.RTCDataChannel.prototype)===window.EventTarget.prototype);`,
    binaryType: `print(ch.binaryType);ch.binaryType='blob';print(ch.binaryType);ch.binaryType='arraybuffer';print(ch.binaryType);`,
    bufferedAmountLowThreshold: `print(ch.bufferedAmountLowThreshold);ch.bufferedAmountLowThreshold=1024;print(ch.bufferedAmountLowThreshold);ch.bufferedAmountLowThreshold=-1;print(ch.bufferedAmountLowThreshold);`,
    bufferedAmount: `print(ch.bufferedAmount);${reject("ch.send('abc')")}print(ch.bufferedAmount);`,
    send: `${reject("ch.send('abc')")}${reject("ch.send(new Uint8Array([1,2]))")}print(ch.readyState);`,
    readyState: `print(ch.readyState);ch.close();print(ch.readyState);`,
    close: `ch.close();ch.close();print(ch.readyState);${reject("ch.send('after')")}`
  });
  for (const [key, value] of Object.entries({
    ordered: false,
    negotiated: true,
    protocol: "'json'",
    maxRetransmits: 2,
    maxPacketLifeTime: 1000,
    id: 123
  })) {
    const opts = `{${key}:${value}${key === "negotiated" ? ",id:7" : ""}}`;
    run(
      "RTCDataChannelInit." + key,
      `const opts:RTCDataChannelInit=${opts};const ch=pc.createDataChannel('a',opts);print(ch.${key},pc.createDataChannel('b').${key});`
    );
    run(
      "RTCDataChannel." + key,
      `const ch=pc.createDataChannel('test',${opts});print(ch.${key},Reflect.set(ch,'${key}',null),ch.${key});`
    );
  }
  run(
    "RTCDataChannel.label",
    `const ch=pc.createDataChannel('a🚲b');print(ch.label,ch.label.length,Reflect.set(ch,'label','other'));` +
      reject("pc.createDataChannel('x'.repeat(65536))")
  );
  const event =
    channel + `const ev=new window.RTCDataChannelEvent('datachannel',{channel:ch});`;
  run(
    "RTCDataChannelEvent",
    event +
      `print(ev instanceof window.Event,ev.type,ev.bubbles);` +
      reject("Reflect.construct(window.RTCDataChannelEvent,['test',{}])")
  );
  group("RTCDataChannelEvent", event, {
    prototype: `print(Object.getPrototypeOf(ev)===window.RTCDataChannelEvent.prototype,window.RTCDataChannelEvent.prototype.constructor===window.RTCDataChannelEvent);`,
    channel: `print(ev.channel===ch,Reflect.set(ev,'channel',null),ev.channel.label);`
  });
  run(
    "RTCDataChannelEventInit.channel",
    channel +
      `const opts:RTCDataChannelEventInit={channel:ch};const ev=new window.RTCDataChannelEvent('datachannel',opts);opts.channel=pc.createDataChannel('another');print(ev.channel===ch,ev.channel===opts.channel);`
  );
}

function rtp({ run, group }: Browser) {
  const pair = transceiver + `const s=tr.sender,r=tr.receiver;`;
  for (const [owner, obj] of [
    ["RTCRtpTransceiver", "tr"],
    ["RTCRtpSender", "s"],
    ["RTCRtpReceiver", "r"]
  ]) {
    run(
      owner,
      pair +
        `print(${obj} instanceof window.${owner},Object.prototype.toString.call(${obj}));` +
        reject(`Reflect.construct(window.${owner},[])`)
    );
    run(
      owner + ".prototype",
      pair +
        `print(Object.getPrototypeOf(${obj})===window.${owner}.prototype,window.${owner}.prototype.constructor===window.${owner});`
    );
    if (owner === "RTCRtpTransceiver") {
      continue;
    }
    run(
      owner + ".getCapabilities",
      `const caps=window.${owner}.getCapabilities('audio')!;print(caps.codecs.some(x=>x.mimeType.toLowerCase()==='audio/opus'),window.${owner}.getCapabilities('unknown'));`
    );
    run(
      owner + ".getParameters",
      pair +
        `const a=${obj}.getParameters();print(a!==${obj}.getParameters(),a.codecs.length,a.headerExtensions.length);`
    );
    run(
      owner + ".track",
      pair +
        `print(${obj}.track?.kind,${obj}.track===tr.${obj === "s" ? "sender" : "receiver"}.track,Reflect.set(${obj},'track',null));`
    );
    run(
      owner + ".transport",
      pair + `print(${obj}.transport,Reflect.set(${obj},'transport',null));`
    );
    run(
      owner + ".getStats",
      pair +
        `const stats=await ${obj}.getStats();print(stats instanceof window.RTCStatsReport,stats.size>=0,stats.has('missing'));`,
      true
    );
  }
  run(
    "RTCPeerConnection.getStats",
    pair +
      `const stats=await pc.getStats();print(stats instanceof window.RTCStatsReport,stats.size>0,stats.has('missing'));`,
    true
  );
  group("RTCRtpTransceiver", pair, {
    direction: `print(tr.direction);tr.direction='sendrecv';print(tr.direction);tr.stop();${reject("tr.direction='inactive'")}`,
    currentDirection: `print(tr.currentDirection);tr.direction='sendonly';print(tr.currentDirection,Reflect.set(tr,'currentDirection',null));`,
    mid: `print(tr.mid,Reflect.set(tr,'mid','0'),tr.mid);`,
    receiver: `print(tr.receiver===pc.getReceivers()[0],tr.receiver.track.kind);`,
    sender: `print(tr.sender===pc.getSenders()[0],tr.sender.track);`,
    stop: `tr.stop();tr.stop();print(tr.direction,tr.currentDirection,pc.getTransceivers().includes(tr));`,
    setCodecPreferences: `const caps=window.RTCRtpReceiver.getCapabilities('audio')!;const opus=caps.codecs.find(x=>x.mimeType.toLowerCase()==='audio/opus')!;tr.setCodecPreferences([opus]);print(opus.clockRate);${reject("tr.setCodecPreferences([{...opus,mimeType:'audio/unsupported'}])")}`
  });
  group("RTCRtpReceiver", pair, {
    getContributingSources: `const a=r.getContributingSources();print(a.length,a!==r.getContributingSources());`,
    getSynchronizationSources: `const a=r.getSynchronizationSources();print(a.length,a!==r.getSynchronizationSources());`,
    jitterBufferTarget: `print(r.jitterBufferTarget);r.jitterBufferTarget=100;print(r.jitterBufferTarget);${reject("r.jitterBufferTarget=-1")}`
  });
  run(
    "RTCRtpSender.replaceTrack",
    pair +
      `await s.replaceTrack(r.track);print(s.track===r.track);await s.replaceTrack(null);print(s.track);`,
    true
  );
  run(
    "RTCRtpSender.setStreams",
    pair +
      `const stream=new window.MediaStream();s.setStreams(stream);tr.direction='sendrecv';const offer=await pc.createOffer();print(offer.sdp!.includes(stream.id));`,
    true
  );
  run(
    "RTCRtpSender.setParameters",
    pair +
      `const opts=s.getParameters();opts.encodings[0].active=false;await s.setParameters(opts);print(s.getParameters().encodings[0].active);` +
      reject("await s.setParameters(opts)"),
    true
  );
  run(
    "RTCRtpSender.dtmf",
    pair +
      `print(s.dtmf instanceof window.RTCDTMFSender,pc.addTransceiver('video').sender.dtmf);`
  );
  const dtmf = pair + `const d=s.dtmf!;`;
  run(
    "RTCDTMFSender",
    dtmf + `print(d instanceof window.EventTarget,Object.prototype.toString.call(d));`
  );
  group("RTCDTMFSender", dtmf, {
    prototype: `print(Object.getPrototypeOf(d)===window.RTCDTMFSender.prototype,window.RTCDTMFSender.prototype.constructor===window.RTCDTMFSender);`,
    canInsertDTMF: `print(d.canInsertDTMF,Reflect.set(d,'canInsertDTMF',true));`,
    toneBuffer: `print(d.toneBuffer.length,Reflect.set(d,'toneBuffer','42'));`,
    insertDTMF: `${reject("d.insertDTMF('123')")}print(d.toneBuffer.length);`
  });
  const caps = `const caps=window.RTCRtpSender.getCapabilities('audio')!;`;
  group("RTCRtpCapabilities", caps, {
    codecs: `print(caps.codecs.some(x=>x.mimeType.toLowerCase()==='audio/opus'));caps.codecs.length=0;print(window.RTCRtpSender.getCapabilities('audio')!.codecs.length>0);`,
    headerExtensions: `print(caps.headerExtensions.length>0,caps.headerExtensions.every(x=>x.uri.length>0));`
  });
  run(
    "RTCRtpHeaderExtensionCapability.uri",
    caps + `print(caps.headerExtensions.some(x=>x.uri.includes('ssrc-audio-level')));`
  );
  for (const key of ["channels", "clockRate", "mimeType", "sdpFmtpLine"]) {
    run(
      "RTCRtpCodec." + key,
      caps +
        `const opus=caps.codecs.find(x=>x.mimeType.toLowerCase()==='audio/opus')!;print(opus.${key});`
    );
  }
  for (const [key, value] of Object.entries({
    direction: "'inactive'",
    streams: "[stream]",
    sendEncodings: "[{rid:'main',active:false}]"
  })) {
    const read =
      key === "streams"
        ? `const offer=await pc.createOffer();print(offer.sdp!.includes(stream.id));`
        : key === "direction"
          ? `print(t.direction);`
          : `print(t.sender.getParameters().encodings[0].active);`;
    run(
      "RTCRtpTransceiverInit." + key,
      `const stream=new window.MediaStream();const opts:RTCRtpTransceiverInit={${key}:${value}};const t=pc.addTransceiver('video',opts);` +
        read,
      key === "streams"
    );
  }
  for (const [key, value] of Object.entries({
    active: false,
    maxBitrate: 250000,
    maxFramerate: 15,
    networkPriority: "'high'",
    priority: "'low'",
    scaleResolutionDownBy: 2
  })) {
    run(
      "RTCRtpEncodingParameters." + key,
      `const opts:RTCRtpEncodingParameters={${key}:${value}};const t=pc.addTransceiver('video',{sendEncodings:[opts]});print(t.sender.getParameters().encodings[0].${key});`
    );
  }
  run(
    "RTCRtpCodingParameters.rid",
    `const tr=pc.addTransceiver('video',{sendEncodings:[{rid:'one'},{rid:'two'}]});print(tr.sender.getParameters().encodings.map(e=>e.rid).join());` +
      reject("pc.addTransceiver('video',{sendEncodings:[{rid:'x'},{rid:'x'}]})")
  );
  run(
    "RTCRtpSendParameters.encodings",
    pair +
      `const opts=s.getParameters();print(opts.encodings.length,opts.encodings[0].active);opts.encodings.length=0;print(s.getParameters().encodings.length);`
  );
  run(
    "RTCRtpSendParameters.transactionId",
    pair +
      `const opts=s.getParameters();print(opts.transactionId.length>0);opts.transactionId='invalid';` +
      reject("await s.setParameters(opts)"),
    true
  );
  for (const key of ["codecs", "headerExtensions"]) {
    run(
      "RTCRtpParameters." + key,
      pair +
        `const opts=s.getParameters();print(opts.${key}.length,opts.${key}!==s.getParameters().${key});`
    );
  }
  run(
    "RTCRtpParameters.rtcp",
    pair + `print(typeof s.getParameters().rtcp,typeof r.getParameters().rtcp);`
  );
}

function events({ run, group }: Browser) {
  const setup = transceiver + stream;
  run(
    "RTCTrackEvent",
    setup +
      trackEvent +
      `print(ev instanceof window.Event,ev.type,ev.bubbles);` +
      reject("Reflect.construct(window.RTCTrackEvent,['track',{}])")
  );
  run(
    "RTCTrackEvent.prototype",
    setup +
      trackEvent +
      `print(Object.getPrototypeOf(ev)===window.RTCTrackEvent.prototype,window.RTCTrackEvent.prototype.constructor===window.RTCTrackEvent);`
  );
  for (const [key, value] of Object.entries({
    receiver: "tr.receiver",
    track: "tr.receiver.track",
    transceiver: "tr",
    streams: "[stream]"
  })) {
    const match = key === "streams" ? "ev.streams[0]===stream" : `ev.${key}===${value}`;
    run(
      "RTCTrackEvent." + key,
      setup + trackEvent + `print(${match},Reflect.set(ev,'${key}',null));`
    );
    run(
      "RTCTrackEventInit." + key,
      setup +
        `const opts:RTCTrackEventInit={receiver:tr.receiver,track:tr.receiver.track,transceiver:tr,streams:[stream]};const ev=new window.RTCTrackEvent('track',opts);delete (opts as Partial<RTCTrackEventInit>).${key};print(${match});`
    );
  }
  for (const [owner, obj, base, types] of [
    [
      "RTCPeerConnection",
      "pc",
      "",
      "connectionstatechange datachannel icecandidate icecandidateerror iceconnectionstatechange icegatheringstatechange negotiationneeded signalingstatechange track"
    ],
    [
      "RTCDataChannel",
      "ch",
      channel,
      "bufferedamountlow close closing error message open"
    ],
    ["RTCDTMFSender", "d", transceiver + "const d=tr.sender.dtmf!;", "tonechange"]
  ]) {
    for (const type of types.split(" ")) {
      const dispatch = `${obj}.dispatchEvent(new window.Event('${type}'));`;
      run(
        owner + ".on" + type,
        base +
          `let n=0;${obj}.on${type}=ev=>{if(ev.target===${obj})n++;};${dispatch}${obj}.on${type}=null;${dispatch}print(n);`
      );
      run(
        owner + "EventMap." + type,
        base +
          `${obj}.addEventListener('${type}',(ev:${owner}EventMap['${type}'])=>print(ev.type,ev.target===${obj},ev.bubbles));` +
          dispatch
      );
    }
    const type = types.split(" ")[0];
    const fire = `${obj}.dispatchEvent(new window.Event('${type}'));print(n);`;
    group(
      owner,
      base + `let n=0;const count=()=>{n++;};${obj}.addEventListener('${type}',count);`,
      {
        addEventListener: `${obj}.addEventListener('${type}',count);${fire}`,
        removeEventListener: `${fire}${obj}.removeEventListener('${type}',count);${fire}`
      }
    );
  }
}
