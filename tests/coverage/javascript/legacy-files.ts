import type { secureBrowser } from "./secure-browser.ts";
// Chromium exposes the legacy entry interfaces through a prefixed factory.
const start = `const fs=await new Promise<FileSystem>((resolve,reject)=>Reflect.apply(Reflect.get(window,'webkitRequestFileSystem'),window,[0,100000,resolve,reject]));const dir=await new Promise<FileSystemEntry>((res,rej)=>fs.root.getDirectory('probe',{create:true},res,rej)) as FileSystemDirectoryEntry;try{`;
const file =
  start +
  `const entry=await new Promise<FileSystemEntry>((res,rej)=>dir.getFile('item',{create:true},res,rej));`;
const end = `}finally{await new Promise<void>((res,rej)=>Reflect.apply(Reflect.get(dir,'removeRecursively'),dir,[res,rej]));}`;

export function legacyFiles({ group }: ReturnType<typeof secureBrowser>) {
  group(
    "FileSystem",
    start,
    {
      "": `print(Object.prototype.toString.call(fs),fs.root.isDirectory);`,
      name: `print(fs.name.length>0,fs.name===dir.filesystem.name);`,
      prototype: `print(Object.getPrototypeOf(fs)[Symbol.toStringTag],Object.getPrototypeOf(fs)===Object.getPrototypeOf(dir.filesystem));`,
      root: `print(fs.root.fullPath,fs.root.name,fs.root.filesystem===fs);`
    },
    end
  );
  group(
    "FileSystemDirectoryEntry",
    start,
    {
      "": `print(Object.prototype.toString.call(dir),dir.fullPath);`,
      prototype: `print(Object.getPrototypeOf(dir)[Symbol.toStringTag],Object.getPrototypeOf(dir)===Object.getPrototypeOf(fs.root));`,
      createReader: `const a=dir.createReader();print(a!==dir.createReader(),Object.prototype.toString.call(a));`,
      getDirectory: `const child=await new Promise<FileSystemEntry>((res,rej)=>dir.getDirectory('sub',{create:true},res,rej));print(child.fullPath,child.isDirectory);`,
      getFile: `const f=await new Promise<FileSystemEntry>((res,rej)=>dir.getFile('note',{create:true},res,rej));print(f.fullPath,f.isFile);`
    },
    end
  );
  group(
    "FileSystemDirectoryReader",
    file + `const reader=dir.createReader();`,
    {
      "": `print(Object.prototype.toString.call(reader),reader!==dir.createReader());`,
      prototype: `print(Object.getPrototypeOf(reader)[Symbol.toStringTag],Object.getPrototypeOf(reader)===Object.getPrototypeOf(fs.root.createReader()));`,
      readEntries: `const read=()=>new Promise<FileSystemEntry[]>((res,rej)=>reader.readEntries(res,rej));print((await read()).map(e=>e.name).join(','),(await read()).length);`
    },
    end
  );
  group(
    "FileSystemEntry",
    file,
    {
      "": `const base=Object.getPrototypeOf(Object.getPrototypeOf(dir));print(base.isPrototypeOf(entry),base[Symbol.toStringTag]);`,
      prototype: `const proto=Object.getPrototypeOf(Object.getPrototypeOf(entry));print(proto===Object.getPrototypeOf(Object.getPrototypeOf(dir)),proto[Symbol.toStringTag]);`,
      filesystem: `print(entry.filesystem===fs,entry.filesystem.root.fullPath);`,
      fullPath: `print(entry.fullPath,dir.fullPath);`,
      getParent: `const parent=await new Promise<FileSystemEntry>((res,rej)=>entry.getParent(res,rej));print(parent.fullPath,parent.isDirectory);`,
      isDirectory: `print(entry.isDirectory,dir.isDirectory);`,
      isFile: `print(entry.isFile,dir.isFile);`,
      name: `print(entry.name,dir.name,fs.root.name);`
    },
    end
  );
  group(
    "FileSystemFileEntry",
    file,
    {
      "": `print(Object.prototype.toString.call(entry),entry.isFile);`,
      prototype: `print(Object.getPrototypeOf(entry)[Symbol.toStringTag],Object.getPrototypeOf(dir)!==Object.getPrototypeOf(entry));`,
      file: `const f=await new Promise<File>((res,rej)=>(entry as FileSystemFileEntry).file(res,rej));print(f.name,f.size,await f.text());`
    },
    end
  );
  group(
    "FileSystemFlags",
    file,
    {
      create: `try{await new Promise<FileSystemEntry>((res,rej)=>dir.getFile('missing',{create:false},res,rej));}catch(e){print((e as Error).name,entry.name);}`,
      exclusive: `try{await new Promise<FileSystemEntry>((res,rej)=>dir.getFile('item',{create:true,exclusive:true},res,rej));}catch(e){print((e as Error).name,entry.name);}`
    },
    end
  );
}
