import type { Case } from "./cases.ts";

// One fresh LuaJIT state per case. Normalize addresses and implementation-specific
// counters to observable properties, and avoid ordering assumptions for tables.
const probes: Record<string, string> = {
  "coroutine.isyieldable": `print(coroutine.isyieldable(), coroutine.wrap(function() return coroutine.isyieldable() end)())`,
  "debug.upvalueid": `local x=1; local function a() return x end; local function b() return x end; local y=1; local function c() return y end
local id=debug.upvalueid(a,1); print(type(id),id==debug.upvalueid(b,1),id~=debug.upvalueid(c,1))
x=8; collectgarbage(); print(id==debug.upvalueid(a,1),(pcall(debug.upvalueid,a,2)))`,
  "debug.upvaluejoin": `local x,y=1,2; local function a() return x end; local function b() return y end; local function old() return x end
print(select('#', debug.upvaluejoin(a,1,b,1))); y=3; print(a(),b(),old())
debug.setupvalue(a,1,5); print(y,b(),old(),debug.upvalueid(a,1)==debug.upvalueid(b,1))
print((pcall(debug.upvaluejoin,a,1,print,1)),(pcall(debug.upvaluejoin,a,1,b,2)))`,
  gcinfo: `print(type(gcinfo()), gcinfo()>0)`,
  newproxy: `local p=newproxy(true); local q=newproxy(p); print(type(q), p~=q, getmetatable(p)==getmetatable(q))
local plain=newproxy(false); print(type(plain),getmetatable(plain),pcall(function() newproxy(plain) end) == false)
getmetatable(p).__index={answer=42}; print(q.answer,pcall(function() return q[1] end))`,
  "package.config": `print(package.config)`,
  "package.searchpath": `local f=assert(io.open('sample.lua','w')); f:close(); print(package.searchpath('sample','missing/?.lua;?.lua')); os.remove('sample.lua')`,
  "table.clear": `local clear=require('table.clear'); local t={1,2,x=3}; local alias=t; local mt={}; setmetatable(t,mt); clear(t); print(next(alias)==nil,getmetatable(t)==mt,clear==table.clear)
t[1]=2; t.x=4; print(alias[1],alias.x)`,
  "table.foreach": `print(table.foreach({x=7},function(k,v) return k..v end))`,
  "table.foreachi": `print(table.foreachi({3,7,9},function(i,v) if i==2 then return v end end))`,
  "table.getn": `print(table.getn({}),table.getn({1,2,x=3}))`,
  "table.move": `local t={1,2,3}; print(table.move(t,1,2,2,t)==t,table.concat(t,','))
table.move(t,2,3,1); local dest={5,6,7}; table.move({[0]=4,[2]=8},0,2,1,dest)
print(t[1],t[2],dest[1],dest[2],dest[3],table.move(t,3,2,1,dest)==dest)`,
  "table.new": `print(table.new==nil); local new=require('table.new'); print(new==table.new,new==require('table.new')); local t=new(2,1); t[1]=4; t.x=7; print(#t,t[1],t.x)`,
  ffi: `print(require('ffi')==ffi, type(ffi))`,
  "ffi.C": `ffi.cdef 'int abs(int);'; print(ffi.C.abs(-7))`,
  "ffi.abi": `print(ffi.abi('le'),ffi.abi('be'))`,
  "ffi.alignof": `print(ffi.alignof('uint8_t'),ffi.alignof('int32_t'))`,
  "ffi.arch": `print(ffi.arch)`,
  "ffi.cast": `print(tonumber(ffi.cast('uint8_t',-1)))`,
  "ffi.cdef": `ffi.cdef 'typedef struct {int x,y;} Point;'; print(ffi.new('Point',3,4).y)`,
  "ffi.copy": `local b=ffi.new('char[4]'); ffi.copy(b,'abc'); local d=ffi.new('char[4]'); ffi.copy(d,b,4); b[0]=90; print(ffi.string(b),ffi.string(d))`,
  "ffi.errno": `ffi.errno(17); print(ffi.errno())`,
  "ffi.fill": `local b=ffi.new('char[4]'); ffi.fill(b,3,65); print(ffi.string(b))`,
  "ffi.gc": `local b=ffi.new('int[1]'); print(ffi.gc(b,function() end)==b,ffi.gc(b,nil)==b)`,
  "ffi.istype": `local v=ffi.new('int[2]'); print(ffi.istype('int[2]',v),ffi.istype('int',v))`,
  "ffi.load": `ffi.cdef 'double cos(double);'; local m=ffi.load('m'); math.cos=nil; print(m.cos(0))`,
  "ffi.metatype": `local T=ffi.metatype('struct { int x; }',{__index={double=function(v) return v.x*2 end}}); print(T(6):double())`,
  "ffi.new": `local a=ffi.new('int[3]',1,2,3); a[1]=-5; print(type(a),a[0],a[1],a[2],ffi.sizeof(a))`,
  "ffi.offsetof": `print(ffi.offsetof('struct { int x,y; }','y'))`,
  "ffi.os": `print(ffi.os)`,
  "ffi.sizeof": `print(ffi.sizeof('uint16_t[3]'))`,
  "ffi.string": `local b=ffi.new('char[3]',65,0,66); print(#ffi.string(b),#ffi.string(b,3))`,
  "ffi.typeinfo": `local t=ffi.typeinfo(tonumber(ffi.typeof('int'))); print(t.size,type(t.info))`,
  "ffi.typeof": `local T=ffi.typeof('int[2]'); print(T(3,4)[1])`,
  jit: `print(require('jit')==jit,type(jit))`,
  "jit.arch": `print(jit.arch)`,
  "jit.attach": `local function f() end; jit.attach(f,'trace'); print(select('#',jit.attach(f)))`,
  "jit.flush": `print(select('#',jit.flush()))`,
  "jit.off": `local u=require('jit.util'); jit.flush(); jit.opt.start('hotloop=2'); local function run() local sum=0; for i=1,100 do sum=sum+i end; return sum end; jit.off(run); print(run(),u.traceinfo(1)==nil); jit.on(run); print(run(),u.traceinfo(1)~=nil); jit.off(); print((jit.status()))`,
  "jit.on": `jit.off(); jit.on(); print((jit.status()))`,
  "jit.opt": `print(require('jit.opt')==jit.opt,type(jit.opt.start))`,
  "jit.opt.start": `print(pcall(jit.opt.start,'hotloop=10'),(pcall(jit.opt.start,'invalid-option')))`,
  "jit.os": `print(jit.os)`,
  "jit.prngstate": `print(type(jit.prngstate()))`,
  "jit.security": `print(jit.security('strhash'))`,
  "jit.status": `print(type(jit.status()))`,
  "jit.util": `print(type(util),type(util.funcinfo))`,
  "jit.util.funcbc": `print(type(util.funcbc(function() return 1 end,1)))`,
  "jit.util.funcinfo": `print(util.funcinfo(function(a,b) return a+b end).params)`,
  "jit.util.funck": `print(util.funck(function() return 'abc' end,-1))`,
  "jit.util.funcuvname": `local x=1; print(util.funcuvname(function() return x end,0))`,
  "jit.util.ircalladdr": `print(type(util.ircalladdr(0)))`,
  "jit.util.traceexitstub": `print(type(util.traceexitstub(0)))`,
  "jit.util.traceinfo": `print(sum,util.traceinfo(1).nins>0); jit.flush(); print(util.traceinfo(1)==nil)`,
  "jit.util.traceir": `print(type(util.traceir(1,1)))`,
  "jit.util.tracek": `print(type(util.tracek(1,-1)))`,
  "jit.util.tracemc": `print(#util.tracemc(1)>0)`,
  "jit.util.tracesnap": `print(type(util.tracesnap(1,0)))`,
  "jit.version": `print(jit.version)`,
  "jit.version_num": `print(jit.version_num)`
};

export const extensions: Case[] = Object.entries(probes).map(([name, body]) => {
  let setup = "";
  if (name.split(".")[0] === "ffi") {
    setup = `local ffi=require('ffi')\n`;
  }
  if (name.startsWith("jit.util")) {
    setup = `local util=require('jit.util')\n`;
  }
  if (name.startsWith("jit.util.trace")) {
    setup += `jit.flush()\njit.opt.start('hotloop=2')\nlocal sum=0\nfor i=1,100 do sum=sum+i end\n`;
  }
  return {
    // A file named ffi.lua or jit.lua would resolve its own require.
    id: name === "ffi" || name === "jit" ? `${name}-module` : name.replaceAll(".", "-"),
    feature: `library/${name}`,
    source: setup + body
  };
});
