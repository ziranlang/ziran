import type { secureBrowser } from "./secure-browser.ts";

const start = `const host=window.parent as Window & typeof globalThis;if(typeof host.navigator.requestMIDIAccess!=='function')throw Error('Missing navigator.requestMIDIAccess');const response=await host.fetch('/probe/midi',{method:'POST'});if(response.status!==204)throw Error(await response.text());const access=await host.navigator.requestMIDIAccess({sysex:false});`;
const input = start + `const port=Array.from(access.inputs.values())[0];`;
const output = start + `const port=Array.from(access.outputs.values())[0];`;
const close = `}finally{await port.close();}`;

export function midiPorts({ run, group }: ReturnType<typeof secureBrowser>) {
  group("MIDIAccess", start, {
    inputs: `const inputs=access.inputs;print(inputs instanceof host.MIDIInputMap,inputs.size>0,Array.from(inputs.values()).every(p=>p.type==='input'));`,
    outputs: `const outputs=access.outputs;print(outputs instanceof host.MIDIOutputMap,outputs.size>0,Array.from(outputs.values()).every(p=>p.type==='output'));`,
    sysexEnabled: `print(access instanceof host.MIDIAccess,access.sysexEnabled);`
  });
  for (const [type, key] of [
    ["Input", "inputs"],
    ["Output", "outputs"]
  ]) {
    run(
      "MIDI" + type + "Map.forEach",
      start +
        `const map=access.${key};let count=0;map.forEach((port,id,owner)=>{if(owner===map&&port===map.get(id)&&port.id===id)count++;});print(count>0,count===map.size);`
    );
  }
  group("MIDIPort", input, {
    open: `try{print(await port.open()===port,port.connection);` + close,
    close:
      `try{await port.open();print(await port.close()===port,port.connection);` + close,
    connection:
      `try{print(port.connection);await port.open();print(port.connection);await port.close();print(port.connection);` +
      close,
    id: `print(typeof port.id,access.inputs.get(port.id)===port);`,
    name: `print(typeof port.name,port.name===access.inputs.get(port.id)!.name);`,
    manufacturer: `print(typeof port.manufacturer,port.manufacturer===access.inputs.get(port.id)!.manufacturer);`,
    version: `print(typeof port.version,port.version===access.inputs.get(port.id)!.version);`,
    state: `print(port.state,access.inputs.has(port.id));`,
    type: `print(port.type,port instanceof host.MIDIInput,port instanceof host.MIDIPort);`
  });
  // Real port state changes are delivered to the port and its owning MIDIAccess.
  for (const [owner, target, setup] of [
    ["MIDIAccess", "access", input],
    ["MIDIPort", "port", input],
    ["MIDIOutput", "port", output]
  ]) {
    const listen =
      setup +
      `try{let calls=0;const handler=(e:MIDIConnectionEvent)=>{if(e.port===port&&e.target===${target}&&e.isTrusted)calls++;};`;
    const attach = `${target}.addEventListener('statechange',handler);`;
    const trigger = `await port.open();await port.close();print(calls);` + close;
    run(owner + ".addEventListener", listen + attach + trigger);
    run(
      owner + ".removeEventListener",
      listen +
        attach +
        `${target}.removeEventListener('statechange',handler);` +
        trigger
    );
    if (owner !== "MIDIOutput") {
      run(
        owner + ".onstatechange",
        listen + `${target}.onstatechange=handler;` + trigger
      );
      run(
        owner + "EventMap.statechange",
        listen +
          `${target}.addEventListener('statechange',(e:${owner}EventMap['statechange'])=>{print(e.type,e.port===port,e.isTrusted);handler(e);},{once:true});` +
          trigger
      );
    }
  }
  // Send no notes. An out-of-range byte must fail during argument conversion.
  run(
    "MIDIOutput.send",
    output +
      `try{await port.open();try{port.send([256]);}catch(e){print((e as Error).name,port.connection);}` +
      close
  );
  const message =
    input +
    `try{await port.open();let count=0;const event=new host.MIDIMessageEvent('midimessage',{data:new Uint8Array([144,60,0])});const handler=(e:MIDIMessageEvent)=>{if(e===event&&e.target===port)count++;};`;
  const fire = `port.dispatchEvent(event);print(count);`;
  group(
    "MIDIInput",
    message,
    {
      addEventListener:
        `port.addEventListener('midimessage',handler,{once:true});` + fire + fire,
      removeEventListener:
        `port.addEventListener('midimessage',handler);port.removeEventListener('midimessage',handler);` +
        fire,
      onmidimessage:
        `port.onmidimessage=handler;` + fire + `port.onmidimessage=null;` + fire
    },
    close
  );
  run(
    "MIDIInputEventMap.midimessage",
    message +
      `port.addEventListener('midimessage',(e:MIDIInputEventMap['midimessage'])=>{if(e===event){print(e.type,e.data!.length,e.isTrusted);handler(e);}});` +
      fire +
      close
  );
}
