import type { secureBrowser } from "./secure-browser.ts";

const context = `const ctx=new window.OfflineAudioContext(2,256,48000);const worklet=ctx.audioWorklet;`;
const moduleSource = `class Tone extends AudioWorkletProcessor {
 static get parameterDescriptors(){return [{name:'level',defaultValue:0.25}];}
 constructor(options){super();this.scale=options.processorOptions.scale;this.broken=options.processorOptions.broken;}
 process(inputs,outputs,parameters){if(this.broken)throw Error('processor failure');const level=parameters.level[0]*this.scale;this.port.postMessage(level);outputs[0].forEach((channel,i)=>channel.fill(level*(i+1)));return true;}
}
registerProcessor('tone',Tone);`;
const load =
  context +
  `const url=window.URL.createObjectURL(new window.Blob([${JSON.stringify(moduleSource)}],{type:'text/javascript'}));try{await worklet.addModule(url,{credentials:'omit'});`;
const end = `}finally{window.URL.revokeObjectURL(url);}`;
const node = `const node=new window.AudioWorkletNode(ctx,'tone',{numberOfInputs:0,numberOfOutputs:1,outputChannelCount:[2],parameterData:{level:0.125},processorOptions:{scale:2,broken:false}});node.connect(ctx.destination);try{`;
const start = load + node;
const close = `}finally{node.port.close();node.disconnect();}` + end;
const render = `const buffer=await ctx.startRendering();`;
const samples = `print(buffer.getChannelData(0)[0],buffer.getChannelData(1)[255]);`;

export function audioWorklets({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "BaseAudioContext.audioWorklet",
    context +
      `print(worklet===ctx.audioWorklet,worklet instanceof window.AudioWorklet);`
  );
  for (const owner of ["Worklet", "AudioWorklet"]) {
    group(owner, context, {
      "": `print(worklet instanceof window.${owner},typeof worklet.addModule);`,
      prototype: `print(window.${owner}.prototype.isPrototypeOf(worklet),window.${owner}.prototype.constructor===window.${owner});`
    });
  }
  run("Worklet.addModule", start + render + samples + close);
  run(
    "WorkletOptions.credentials",
    start + render + `print(buffer.length,buffer.getChannelData(0)[128]);` + close
  );
  group(
    "AudioWorkletNode",
    start,
    {
      "":
        `print(node instanceof window.AudioWorkletNode,node instanceof window.AudioNode);` +
        render +
        samples,
      prototype: `print(Object.getPrototypeOf(node)===window.AudioWorkletNode.prototype,node.constructor===window.AudioWorkletNode);`,
      parameters:
        `const level=node.parameters.get('level')!;print(level.defaultValue,level.value);level.value=0.0625;` +
        render +
        samples,
      port:
        `const message=new Promise<MessageEvent>(resolve=>{node.port.onmessage=resolve;});` +
        render +
        `const e=await message;print(e.data,e.target===node.port,buffer.getChannelData(0)[0]);`
    },
    close
  );
  group(
    "AudioWorkletNodeOptions",
    start + render,
    {
      numberOfInputs: `print(node.numberOfInputs,buffer.length);`,
      numberOfOutputs: `print(node.numberOfOutputs,buffer.numberOfChannels);`,
      outputChannelCount: `print(buffer.numberOfChannels);` + samples,
      parameterData: `print(node.parameters.get('level')!.value,buffer.getChannelData(0)[0]);`,
      processorOptions: `print(buffer.getChannelData(0)[0]/node.parameters.get('level')!.value);`
    },
    close
  );
  group(
    "AudioParamMap",
    start + `const map=node.parameters;`,
    {
      "": `print(map instanceof window.AudioParamMap,map.size,map.get('level')!.value);`,
      prototype: `print(Object.getPrototypeOf(map)===window.AudioParamMap.prototype,map.constructor===window.AudioParamMap);`,
      forEach: `map.forEach((v,k,m)=>print(k,v.value,m===map));`
    },
    close
  );
  // Chromium reports an ErrorEvent named "error" through onprocessorerror.
  // Await the property callback and measure which registered listeners fired.
  const failure =
    load +
    node.replace("broken:false", "broken:true") +
    `const routes:string[]=[];const error=new Promise<ErrorEvent>(resolve=>{node.onprocessorerror=e=>{routes.push('property');resolve(e);};});`;
  const observe =
    render +
    `const event=await error;print(event.type,event.target===node,buffer.getChannelData(0)[0]);`;
  const listen = `let calls=0;const handler=()=>{calls++;routes.push('processorerror');};const ordinary=()=>{calls++;routes.push('error');};node.addEventListener('processorerror',handler);node.addEventListener('error',ordinary);`;
  group(
    "AudioWorkletNode",
    failure,
    {
      addEventListener: listen + observe + `print(calls);print(routes.join(','));`,
      removeEventListener:
        listen +
        `node.removeEventListener('processorerror',handler);node.removeEventListener('error',ordinary);` +
        observe +
        `print(calls);`,
      onprocessorerror:
        observe + `node.onprocessorerror=null;print(node.onprocessorerror===null);`
    },
    close
  );
  run(
    "AudioWorkletNodeEventMap.processorerror",
    failure +
      render +
      `const e:AudioWorkletNodeEventMap['processorerror']=await error;print(e.type,e.isTrusted,e.target===node,e instanceof window.ErrorEvent);` +
      close
  );
}
