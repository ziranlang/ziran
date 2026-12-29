import type { browserProbes } from "./browser.ts";
import { negotiate, withPeers } from "./rtc-negotiation.ts";
// Negotiate directly between two peers in the same document. No camera, microphone or ICE service.
const peers = `const a=new window.RTCPeerConnection({iceServers:[]}),b=new window.RTCPeerConnection({iceServers:[]});`;
const video = `const c=document.createElement('canvas');c.width=64;c.height=48;const ctx=c.getContext('2d')!;const stream=c.captureStream(20);const track=stream.getVideoTracks()[0];let step=0;const timer=window.setInterval(()=>{ctx.fillStyle=step++%2?'red':'blue';ctx.fillRect(0,0,64,48);},40);`;
const audio = `const ac=new window.AudioContext();const osc=ac.createOscillator();const dest=ac.createMediaStreamDestination();osc.connect(dest);osc.start();const stream=dest.stream;const track=stream.getAudioTracks()[0];`;
const addTrack = `const sender=a.addTrack(track,stream);`;
const simulcast = `const sender=a.addTransceiver(track,{direction:'sendonly',streams:[stream],sendEncodings:[{rid:'low',scaleResolutionDownBy:2},{rid:'high',scaleResolutionDownBy:1}]}).sender;`;
const close = `track.stop();a.close();b.close();`;
const report = `const stats=await a.getStats();`;

export function rtcStatistics({ run }: ReturnType<typeof browserProbes>) {
  function basic(name: string, body: string) {
    run(name, peers + `try{` + report + body + `}finally{a.close();b.close();}`, true);
  }
  basic(
    "RTCStatsReport",
    `print(stats instanceof window.RTCStatsReport,Object.prototype.toString.call(stats),stats.size>0);`
  );
  basic(
    "RTCStatsReport.prototype",
    `print(Object.getPrototypeOf(stats)===window.RTCStatsReport.prototype,stats.constructor===window.RTCStatsReport);`
  );
  basic(
    "RTCStatsReport.forEach",
    `let count=0;stats.forEach((s,k,m)=>{if(m===stats&&m.get(k).id===s.id)count++;});print(count>0,count===stats.size);`
  );
  for (const [key, check] of Object.entries({
    id: `s.id===k&&stats.has(s.id)`,
    timestamp: `Number.isFinite(s.timestamp)&&s.timestamp>0`,
    type: `s.type==='peer-connection'`
  })) {
    basic(
      "RTCStats." + key,
      `let found=false;stats.forEach((s,k)=>{if(${check})found=true;});print(found);`
    );
  }
  function field(owner: string, type: string, keys: string, kind = "video") {
    for (const key of keys.split(" ")) {
      const incoming = type === "inbound-rtp";
      const pair = type === "candidate-pair";
      const source = incoming ? "b" : "a";
      const value = `s.${key}`;
      const reference: Record<string, string> = {
        transportId: "transport",
        localCertificateId: "certificate",
        remoteCertificateId: "certificate",
        selectedCandidatePairId: "candidate-pair",
        localCandidateId: "local-candidate",
        remoteCandidateId: "remote-candidate",
        codecId: "codec",
        mediaSourceId: "media-source",
        remoteId: incoming ? "remote-outbound-rtp" : "remote-inbound-rtp",
        playoutId: "media-playout"
      };
      const checks: Record<string, string> = {
        frameWidth: "v===64",
        frameHeight: "v===48",
        kind: `v==='video'`,
        trackIdentifier: `v===b.getReceivers()[0].track.id`,
        qualityLimitationReason: `['none','bandwidth','cpu','other'].includes(v)`,
        qualityLimitationDurations: `Number.isFinite(v.none)&&v.none>=0`,
        active: "v===true",
        nominated: "v===true",
        state: `v==='succeeded'`,
        dtlsState: `v==='connected'`,
        iceState: `v==='connected'||v==='completed'`,
        dtlsRole: `v==='client'||v==='server'`,
        iceRole: `v==='controlling'||v==='controlled'`,
        mid: `v===${source}.getTransceivers()[0].mid`,
        ssrc: `Number.isInteger(v)&&v>0`,
        audioLevel: `v>=0&&v<=1`,
        packetsLost: `Number.isInteger(v)`
      };
      const text =
        "dtlsCipher iceLocalUsernameFragment srtpCipher tlsVersion scalabilityMode".split(
          " "
        );
      const positive =
        "bytesSent bytesReceived packetsSent packetsReceived framesEncoded framesDecoded framesReceived framesSent framesPerSecond lastPacketSentTimestamp lastPacketReceivedTimestamp".split(
          " "
        );
      const check = reference[key]
        ? `stats.get(v)?.type==='${reference[key]}'`
        : (checks[key] ??
          (text.includes(key)
            ? `typeof v==='string'&&v.length>0`
            : `Number.isFinite(v)&&v${positive.includes(key) ? ">" : ">="}0`));
      // Observe the selected pair only. Other pairs can still be waiting for connectivity checks.
      const match = pair ? `s.type==='transport'` : `s.type==='${type}'`;
      const find = pair ? `stats.get(s.selectedCandidatePairId)` : "s";
      // Chromium can report zero playout counters even after audio packets arrive.
      const ready = incoming
        ? kind === "audio"
          ? `s.packetsReceived!>=5&&s.bytesReceived!>0`
          : `(s as RTCInboundRtpStreamStats).framesDecoded!>=2`
        : type === "outbound-rtp"
          ? `(s as RTCOutboundRtpStreamStats).framesEncoded!>=2`
          : pair
            ? `s.nominated&&s.bytesSent!>0`
            : `s.dtlsState==='connected'&&s.bytesSent!>0`;
      const sample = `for(let i=0;i<200;i++){const stats=await ${source}.getStats();let row:RTCStats|undefined;stats.forEach(s=>{if(${match})row=${find};});const s=row as ${owner}|undefined;if(s&&${ready}&&${value}!==undefined){const v=${value}!;print(s.type,typeof v,${check});break;}if(i===199)throw Error('missing ${owner}.${key}');await wait();}`;
      const sound = kind === "audio";
      run(
        owner + "." + key,
        withPeers(
          peers +
            (sound ? audio : video) +
            `try{` +
            addTrack +
            negotiate +
            sample +
            `}finally{` +
            (sound ? `osc.stop();await ac.close();` : `window.clearInterval(timer);`) +
            close +
            `}`
        ),
        true
      );
    }
  }
  field(
    "RTCTransportStats",
    "transport",
    "bytesReceived bytesSent dtlsCipher dtlsRole dtlsState iceLocalUsernameFragment iceRole iceState localCertificateId packetsReceived packetsSent remoteCertificateId selectedCandidatePairChanges selectedCandidatePairId srtpCipher tlsVersion"
  );
  field(
    "RTCIceCandidatePairStats",
    "candidate-pair",
    "availableOutgoingBitrate bytesDiscardedOnSend bytesReceived bytesSent consentRequestsSent currentRoundTripTime lastPacketReceivedTimestamp lastPacketSentTimestamp localCandidateId nominated packetsDiscardedOnSend packetsReceived packetsSent remoteCandidateId requestsReceived requestsSent responsesReceived responsesSent state totalRoundTripTime transportId"
  );
  field("RTCRtpStreamStats", "outbound-rtp", "codecId kind ssrc transportId");
  field("RTCSentRtpStreamStats", "outbound-rtp", "bytesSent packetsSent");
  field(
    "RTCReceivedRtpStreamStats",
    "inbound-rtp",
    "jitter packetsLost packetsReceived"
  );
  field(
    "RTCOutboundRtpStreamStats",
    "outbound-rtp",
    "active firCount frameHeight framesEncoded framesPerSecond framesSent frameWidth headerBytesSent hugeFramesSent keyFramesEncoded mediaSourceId mid nackCount pliCount qpSum qualityLimitationDurations qualityLimitationReason qualityLimitationResolutionChanges remoteId retransmittedBytesSent retransmittedPacketsSent rtxSsrc scalabilityMode targetBitrate totalEncodedBytesTarget totalEncodeTime totalPacketSendDelay"
  );
  field(
    "RTCInboundRtpStreamStats",
    "inbound-rtp",
    "bytesReceived firCount frameHeight framesAssembledFromMultiplePackets framesDecoded framesDropped framesPerSecond framesReceived frameWidth freezeCount headerBytesReceived jitterBufferDelay jitterBufferEmittedCount jitterBufferMinimumDelay jitterBufferTargetDelay keyFramesDecoded lastPacketReceivedTimestamp mid nackCount pauseCount pliCount qpSum remoteId retransmittedBytesReceived retransmittedPacketsReceived rtxSsrc totalAssemblyTime totalDecodeTime totalFreezesDuration totalInterFrameDelay totalPausesDuration totalProcessingDelay totalSquaredInterFrameDelay trackIdentifier"
  );
  field(
    "RTCInboundRtpStreamStats",
    "inbound-rtp",
    "audioLevel concealedSamples concealmentEvents fecPacketsDiscarded fecPacketsReceived insertedSamplesForDeceleration packetsDiscarded playoutId removedSamplesForAcceleration silentConcealedSamples totalAudioEnergy totalSamplesDuration totalSamplesReceived",
    "audio"
  );
  // The answer can accept fewer simulcast layers than the offer. Check the active encoding.
  run(
    "RTCOutboundRtpStreamStats.rid",
    withPeers(
      peers +
        video +
        `try{` +
        simulcast +
        negotiate +
        `const encodings=sender.getParameters().encodings;for(let i=0;i<200;i++){const stats=await sender.getStats();let sent:RTCOutboundRtpStreamStats|undefined;stats.forEach(s=>{if(s.type==='outbound-rtp'&&s.framesSent>0)sent=s;});if(sent){print(typeof sent.rid,encodings.some(e=>e.rid===sent!.rid),sent.rid==='low'||sent.rid==='high');break;}if(i===199)throw Error('no simulcast packets');await wait();}}finally{window.clearInterval(timer);` +
        close +
        `}`
    ),
    true
  );
}
