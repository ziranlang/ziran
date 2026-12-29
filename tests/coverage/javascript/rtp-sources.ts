import type { secureBrowser } from "./secure-browser.ts";
import { negotiate, withPeers } from "./rtc-negotiation.ts";
// A synchronization source inherits the RTCRtpContributingSource fields.
// Compare those fields against actual audio packets from a local oscillator.
const peers = `const a=new window.RTCPeerConnection({iceServers:[]}),b=new window.RTCPeerConnection({iceServers:[]});`;
const audio = `const context=new window.AudioContext();const tone=context.createOscillator();const destination=context.createMediaStreamDestination();tone.connect(destination);tone.start();const stream=destination.stream;const track=stream.getAudioTracks()[0];const player=window.parent.document.createElement('audio');try{a.addTrack(track,stream);`;
const inspect = `const receiver=b.getReceivers()[0];player.srcObject=new window.MediaStream([receiver.track]);player.volume=0.01;await player.play();for(let i=0;i<200;i++){const sources=receiver.getSynchronizationSources();const sample:RTCRtpContributingSource|undefined=sources[0];if(sample&&sample.audioLevel!==undefined&&sample.audioLevel>0){const again=receiver.getSynchronizationSources()[0];`;
const end = `break;}if(i===199)throw Error('Missing active RTP audio source');await wait();}}finally{player.pause();player.srcObject=null;tone.stop();track.stop();a.close();b.close();await context.close();}`;

export function rtpSources({ run }: ReturnType<typeof secureBrowser>) {
  for (const [key, body] of Object.entries({
    audioLevel: `print(Number.isFinite(sample.audioLevel),sample.audioLevel>0&&sample.audioLevel<=1,sample.audioLevel===again.audioLevel);`,
    rtpTimestamp: `if(sample.rtpTimestamp!==again.rtpTimestamp)throw Error('Unstable RTP snapshot');await wait();const next=receiver.getSynchronizationSources()[0];if(next.rtpTimestamp===sample.rtpTimestamp){if(i===199)throw Error('No RTP timestamp advance');continue;}print(Number.isInteger(sample.rtpTimestamp),sample.rtpTimestamp>=0&&sample.rtpTimestamp<=4294967295,next.source===sample.source);`,
    source: `const stats=await receiver.getStats();let matches=0;stats.forEach(s=>{if(s.type==='inbound-rtp'&&s.ssrc===sample.source)matches++;});print(Number.isInteger(sample.source),matches);`,
    timestamp: `print(Number.isFinite(sample.timestamp),sample.timestamp>=0,sample.timestamp===again.timestamp);`
  })) {
    run(
      "RTCRtpContributingSource." + key,
      withPeers(peers + audio + negotiate + inspect + body + end)
    );
  }
}
