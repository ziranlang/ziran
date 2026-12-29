// Exchange full descriptions because the probes do not signal trickled candidates.
// Local host-name resolution can leave both peers in 'new' with no candidate pair.
// Repeat only that setup on fresh peers. The surrounding finally blocks close
// every track, peer and worker before continuing. Never retry an observation.
export function withPeers(body: string) {
  return `for(let attempt=0;attempt<3;attempt++){${body}break;}`;
}

export const negotiate = `
const wait=()=>new Promise<void>(resolve=>window.setTimeout(resolve,25));
const gather=async(p:RTCPeerConnection)=>{
  await p.setLocalDescription();
  for(let i=0;i<400&&p.iceGatheringState!=='complete';i++)await wait();
  if(p.iceGatheringState!=='complete')throw Error('ICE gathering timed out');
  return p.localDescription!;
};
await b.setRemoteDescription(await gather(a));
await a.setRemoteDescription(await gather(b));
for(let i=0;i<160&&(a.connectionState!=='connected'||b.connectionState!=='connected');i++)await wait();
if(a.connectionState==='new'&&b.connectionState==='new'&&attempt<2)continue;
if(a.connectionState!=='connected'||b.connectionState!=='connected')throw Error('connection timed out: '+a.connectionState+' / '+b.connectionState);
`;
