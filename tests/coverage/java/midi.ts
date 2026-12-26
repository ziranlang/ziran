import type { Case } from "./cases.ts";
export const midi: Case[] = [];
const pkg = "javax.sound.midi.",
  short = pkg + "ShortMessage",
  meta = pkg + "MetaMessage",
  sysex = pkg + "SysexMessage",
  msg = pkg + "MidiMessage",
  event = pkg + "MidiEvent",
  track = pkg + "Track",
  seq = pkg + "Sequence",
  format = pkg + "MidiFileFormat",
  patch = pkg + "Patch",
  voice = pkg + "VoiceStatus";
function group(owner: string, setup: string, items: string[][]) {
  for (const [sig, expr, extra] of items) {
    const api = owner + "." + sig;
    midi.push({
      api,
      id: "midi-" + api,
      section: "",
      batch: true,
      setup: `String out="";try{${setup}${extra ?? ""}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("MIDI failed");}`,
      expression: "out"
    });
  }
}
const note = `new ${short}(144,3,60,110)`,
  ev = `new ${event}(${note},960)`,
  tempo = `new ${meta}(81,new byte[]{6,26,-128},3)`,
  sx = `new ${sysex}(240,new byte[]{1,2,-9},3)`,
  full = `new byte[]{-16,1,2,-9}`;
for (const [type, sig, args, expr] of [
  [short, "", "", "getData1()"],
  [short, "int", "248", "getStatus()"],
  [short, "int,int,int", "192,65,0", "getLength()"],
  [short, "int,int,int,int", "144,4,62,108", "getStatus()"],
  [meta, "", "", "getLength()"],
  [meta, "int,byte[],int", "1,new byte[130],130", "getMessage()[2]"],
  [sysex, "", "", "getLength()"],
  [sysex, "byte[],int", full + ",4", "getData()[2]"],
  [sysex, "int,byte[],int", "247,new byte[]{5,9},2", "getStatus()"],
  [patch, "int,int", "4,9", "getProgram()"],
  [voice, "", "", "volume"]
])
  group(type, "", [
    [type.slice(pkg.length) + `(${sig})`, `new ${type}(${args}).${expr}`]
  ]);
for (const [type, value] of [
  [short, note],
  [meta, tempo],
  [sysex, sx],
  [msg, note]
])
  group(type, `${type} a=${value};`, [["clone()", "a.clone()!=a"]]);
group(msg, `${msg} a=${note};`, [
  ["getMessage()", "a.getMessage()[0]", "byte[] b=a.getMessage();b[0]=0;"],
  ["getStatus()", "a.getStatus()"],
  ["getLength()", "a.getLength()"]
]);
group(short, `var a=${note};`, [
  ...["Channel", "Command", "Data1", "Data2"].map((x) => [`get${x}()`, `a.get${x}()`]),
  ["setMessage(int)", "a.getLength()", "a.setMessage(250);"],
  ["setMessage(int,int,int)", "a.getData1()", "a.setMessage(192,19,0);"],
  ["setMessage(int,int,int,int)", "a.getStatus()", "a.setMessage(128,7,61,0);"]
]);
group(meta, `var a=${tempo};`, [
  ["getType()", "a.getType()"],
  ["getData()", "a.getData()[2]"],
  ["setMessage(int,byte[],int)", "a.getLength()", "a.setMessage(1,new byte[128],128);"]
]);
group(sysex, `var a=${sx};`, [
  ["getData()", "a.getData()[2]"],
  ["setMessage(byte[],int)", "a.getStatus()", `a.setMessage(${full},4);`],
  [
    "setMessage(int,byte[],int)",
    "a.getData()[0]",
    "a.setMessage(247,new byte[]{17,23},2);"
  ]
]);
group(patch, `var a=new ${patch}(64,83);`, [
  ["getBank()", "a.getBank()"],
  ["getProgram()", "a.getProgram()"]
]);
group(event, `var a=${ev};`, [
  [`MidiEvent(${msg},long)`, "a.getTick()"],
  ["getTick()", "a.getTick()"],
  ["setTick(long)", "a.getTick()", "a.setTick(360);"],
  ["getMessage()", "a.getMessage().getStatus()"]
]);
const sequence = `var s=new ${seq}(0.0f,480,2);var t=s.getTracks()[0];var e=${ev};t.add(e);`;
group(track, sequence, [
  [`add(${event})`, 't.add(e)+"/"+t.size()'],
  [`remove(${event})`, 't.remove(e)+"/"+t.size()'],
  ["get(int)", "t.get(0).getTick()", `t.add(new ${event}(${note},30));`],
  ["size()", "t.size()"],
  ["ticks()", "t.ticks()"]
]);
group(seq, sequence, [
  ["Sequence(float,int)", `new ${seq}(24.0f,12).getResolution()`],
  ["Sequence(float,int,int)", "s.getTracks().length"],
  ["getTracks()", "s.getTracks()[0].size()"],
  ["getTickLength()", "s.getTickLength()"],
  [
    "getMicrosecondLength()",
    "s.getMicrosecondLength()",
    `t.add(new ${event}(${tempo},480));`
  ],
  ["getResolution()", "s.getResolution()"],
  ["getDivisionType()", "s.getDivisionType()==0.0f"],
  ["createTrack()", 's.createTrack().size()+"/"+s.getTracks().length'],
  [`deleteTrack(${track})`, 's.deleteTrack(t)+"/"+s.getTracks().length']
]);
const fileArgs = "1,25.0f,80,420,1700000";
group(format, `var a=new ${format}(${fileArgs});`, [
  ["MidiFileFormat(int,float,int,int,long)", "a.getType()"],
  ...["Type", "ByteLength", "Resolution", "MicrosecondLength"].map((x) => [
    `get${x}()`,
    `a.get${x}()`
  ]),
  ["getDivisionType()", "a.getDivisionType()==25.0f"]
]);
group(format, `var a=new ${format}(${fileArgs},java.util.Map.of("title","Demo"));`, [
  ["MidiFileFormat(int,float,int,int,long,java.util.Map)", 'a.getProperty("title")'],
  ["getProperty(java.lang.String)", 'a.getProperty("title")']
]);
const sound = "javax.sound.sampled.",
  af = sound + "AudioFormat",
  file = sound + "AudioFileFormat",
  stream = sound + "AudioInputStream",
  enc = af + ".Encoding",
  ft = file + ".Type",
  label = `new ${enc}("PCM_SIGNED")`,
  wave = `new ${ft}("WAVE","wav")`,
  pcm = `new ${af}(44100.0f,16,2,true,false)`,
  args = `${label},44100.0f,16,2,4,44100.0f,false`,
  sig = `${enc},float,int,int,int,float,boolean`,
  map = 'java.util.Map.of("tag","test")';
for (const [owner, value, ctor] of [
  [enc, label, "Encoding(java.lang.String)"],
  [ft, wave, "Type(java.lang.String,java.lang.String)"]
])
  group(owner, `var a=${value};`, [
    [ctor, "a.toString()"],
    ["toString()", "a.toString()"],
    ["hashCode()", "a.hashCode()"],
    ["equals(java.lang.Object)", `a.equals(${value})`]
  ]);
group(ft, `var a=${wave};`, [["getExtension()", "a.getExtension()"]]);
group(af, `var a=${pcm};`, [
  ["AudioFormat(float,int,int,boolean,boolean)", "a.getFrameSize()"],
  [`AudioFormat(${sig})`, `new ${af}(${args}).getChannels()`],
  [`matches(${af})`, `a.matches(new ${af}(${args}))`],
  ["getEncoding()", "a.getEncoding().toString()"],
  ["isBigEndian()", "a.isBigEndian()"],
  ["toString()", "a.toString()"],
  ...["Channels", "FrameSize", "SampleSizeInBits"].map((n) => [
    `get${n}()`,
    `a.get${n}()`
  ]),
  ...["FrameRate", "SampleRate"].map((n) => [`get${n}()`, `a.get${n}()==44100.0f`])
]);
group(af, `var a=new ${af}(${args},${map});`, [
  [`AudioFormat(${sig},java.util.Map)`, 'a.getProperty("tag")'],
  ["getProperty(java.lang.String)", 'a.getProperty("tag")']
]);
group(file, `var a=new ${file}(${wave},${pcm},200);`, [
  [`AudioFileFormat(${ft},${af},int)`, "a.getFrameLength()"],
  ["getType()", "a.getType().getExtension()"],
  ["getFormat()", "a.getFormat().getChannels()"],
  ["getFrameLength()", "a.getFrameLength()"],
  ["getByteLength()", "a.getByteLength()"],
  ["toString()", "a.toString()"]
]);
group(file, `var a=new ${file}(${wave},${pcm},220,${map});`, [
  [`AudioFileFormat(${ft},${af},int,java.util.Map)`, 'a.getProperty("tag")'],
  ["getProperty(java.lang.String)", 'a.getProperty("tag")']
]);
const source = "new java.io.ByteArrayInputStream(new byte[]{1,2,3,4,5,6,7,8,9,10})";
group(stream, `var a=new ${stream}(${source},${pcm},2);byte[] b=new byte[9];`, [
  [`AudioInputStream(java.io.InputStream,${af},long)`, "a.available()"],
  ["getFormat()", "a.getFormat().getFrameSize()"],
  ["getFrameLength()", "a.getFrameLength()"],
  ["available()", "a.available()", "a.read(b,0,5);"],
  ["read(byte[])", 'a.read(b)+"/"+b[7]'],
  ["read(byte[],int,int)", 'a.read(b,2,6)+"/"+b[5]'],
  ["skip(long)", 'a.skip(7)+"/"+a.available()'],
  ["markSupported()", "a.markSupported()"],
  ["mark(int)", "a.available()", "a.mark(20);a.skip(4);a.reset();"],
  ["reset()", "a.available()", "a.skip(4);a.mark(20);a.read(b);a.reset();"],
  ["close()", "a.getFrameLength()", "a.close();"]
]);
group(stream, `var a=new ${stream}(${source},new ${af}(8000.0f,8,1,false,false),3);`, [
  ["read()", "a.read()+a.read()+a.read()+a.read()"]
]);
for (const [owner, expr] of [
  [af, `new ${af}(${args},${map})`],
  [file, `new ${file}(${wave},${pcm},200,${map})`],
  [format, `new ${format}(${fileArgs},${map})`]
])
  group(owner, `var a=${expr};`, [["properties()", 'a.properties().get("tag")']]);
for (const [owner, names] of [
  [enc, ["PCM_SIGNED", "PCM_UNSIGNED", "PCM_FLOAT", "ALAW", "ULAW"]],
  [ft, ["WAVE", "AU", "AIFC", "AIFF", "SND"]]
] as const)
  for (const label of names) {
    const field = owner + "." + label;
    midi.push({
      id: "sound-field-" + field,
      field,
      section: "",
      batch: true,
      expression: field + (owner === enc ? ".toString()" : ".getExtension()")
    });
  }
