import { verify } from "./api.ts";

verify(
  ["interface/Worklet", "interface/WorkletGlobalScope"],
  `const c=new OfflineAudioContext(1,128,44100);const source="if(!(globalThis instanceof WorkletGlobalScope))throw new Error('wrong scope');registerProcessor('gain', class extends AudioWorkletProcessor {process(){return true;}});";const url=URL.createObjectURL(new Blob([source],{type:'text/javascript'}));c.audioWorklet.addModule(url).then(()=>{const a=new AudioWorkletNode(c,'gain');print(c.audioWorklet instanceof window.Worklet && a.port instanceof MessagePort);},()=>print(false));`
);
verify(
  ["dictionary/WorkletOptions", "dict-member/WorkletOptions.credentials"],
  `const c=new OfflineAudioContext(1,128,44100);const url=URL.createObjectURL(new Blob([''],{type:'text/javascript'}));c.audioWorklet.addModule(url,{credentials:'bad'}).then(()=>print(false),e=>print(e.name==='TypeError'));`
);
verify(["Document.domain"], `print(document.domain===location.hostname);`);
verify(
  ["dict-member/FocusOptions.focusVisible"],
  `const a=document.createElement('button');document.body.append(a);a.focus({focusVisible:false});const inactive=!a.matches(':focus-visible') && a.matches(':focus');a.blur();a.focus({focusVisible:true});print(inactive && a.matches(':focus-visible'));`
);
verify(
  ["dict-member/SetHTMLUnsafeOptions.runScripts"],
  `const a=document.createElement('div');document.body.append(a);a.setHTMLUnsafe('<script>window.mark=7</script>');const first=window.mark===undefined;a.setHTMLUnsafe('<script>window.mark=9</script>',{runScripts:true});print(first && window.mark===9);`
);
