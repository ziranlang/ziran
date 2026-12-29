import type { secureBrowser } from "./secure-browser.ts";

const manager = `const storage=window.navigator.storage;`;
const start =
  manager +
  `const root=await storage.getDirectory();const dir=await root.getDirectoryHandle('probe',{create:true});try{`;
const file =
  start +
  `const file=await dir.getFileHandle('note',{create:true});const text=async()=>await (await file.getFile()).text();`;
const end = `}finally{await root.removeEntry('probe',{recursive:true});}`;
const writer = file + `const out=await file.createWritable();`;

export function privateFiles({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "NavigatorStorage.storage",
    manager +
      `print(storage===window.navigator.storage,(await storage.getDirectory()).kind);`
  );
  group("StorageManager", manager, {
    "": `print(storage instanceof window.StorageManager,typeof await storage.persisted());`,
    prototype: `print(Object.getPrototypeOf(storage)===window.StorageManager.prototype,storage.constructor===window.StorageManager);`,
    estimate: `const e=await storage.estimate();print(Number.isFinite(e.usage),e.quota!>=e.usage!);`,
    getDirectory: `const first=await storage.getDirectory();print(first.name,first.kind,await first.isSameEntry(await storage.getDirectory()));`,
    persist: `const granted=await storage.persist();print(typeof granted,granted===await storage.persisted());`,
    persisted: `const before=await storage.persisted();await storage.getDirectory();print(typeof before,before===await storage.persisted());`
  });
  group("StorageEstimate", manager + `const e=await storage.estimate();`, {
    usage: `print(typeof e.usage,e.usage!>=0);`,
    quota: `print(typeof e.quota,e.quota!>0);`
  });
  group(
    "FileSystemHandle",
    file,
    {
      "": `print(file instanceof window.FileSystemHandle,dir instanceof window.FileSystemHandle);`,
      prototype: `print(Object.getPrototypeOf(Object.getPrototypeOf(file))===window.FileSystemHandle.prototype,Object.getPrototypeOf(Object.getPrototypeOf(dir))===window.FileSystemHandle.prototype);`,
      isSameEntry: `print(await file.isSameEntry(await dir.getFileHandle('note')),await file.isSameEntry(dir));`,
      kind: `const handles:FileSystemHandle[]=[file,dir];print(handles.map(h=>h.kind).join(','));`,
      name: `const handles:FileSystemHandle[]=[dir,file];print(handles.map(h=>h.name).join('/'));`
    },
    end
  );
  group(
    "FileSystemDirectoryHandle",
    file,
    {
      "": `print(dir instanceof window.FileSystemDirectoryHandle,await root.isSameEntry(dir));`,
      prototype: `print(Object.getPrototypeOf(dir)===window.FileSystemDirectoryHandle.prototype,dir.constructor===window.FileSystemDirectoryHandle);`,
      kind: `print(dir.kind,root.kind,Reflect.set(dir,'kind','file'));`,
      getDirectoryHandle: `const d=await dir.getDirectoryHandle('child',{create:true});print(d.name,await d.isSameEntry(await dir.getDirectoryHandle('child')));`,
      getFileHandle: `const f=await dir.getFileHandle('note');print(f.name,await f.isSameEntry(file));try{await dir.getFileHandle('missing');}catch(e){print((e as Error).name);}`,
      resolve: `print(JSON.stringify(await root.resolve(file)),JSON.stringify(await dir.resolve(root)));`,
      removeEntry: `await dir.removeEntry('note');try{await dir.getFileHandle('note');}catch(e){print((e as Error).name);}`,
      entries: `for await(const [key,h] of dir.entries())print(key,h.name,h.kind);`,
      keys: `for await(const key of dir.keys())print(key);`,
      values: `for await(const h of dir.values())print(h.kind,await h.isSameEntry(file));`,
      "[Symbol.asyncIterator]": `const iter=dir[Symbol.asyncIterator]();const one=await iter.next();if(!one.done)print(one.value[0],one.value[1].kind);print((await iter.next()).done);`
    },
    end
  );
  run(
    "FileSystemDirectoryHandleAsyncIterator.[Symbol.asyncIterator]",
    file +
      `const iter=dir.keys();print(iter[Symbol.asyncIterator]()===iter,(await iter.next()).value,(await iter.next()).done);` +
      end
  );
  for (const [kind, key] of [
    ["Directory", "child"],
    ["File", "note"]
  ]) {
    run(
      "FileSystemGet" + kind + "Options.create",
      start +
        `let reads=0;const h=await dir.get${kind}Handle('${key}',{get create(){reads++;return true;}});print(reads,h.name,h.kind,await h.isSameEntry(await dir.get${kind}Handle('${key}')));` +
        end
    );
  }
  run(
    "FileSystemRemoveOptions.recursive",
    file +
      `const child=await dir.getDirectoryHandle('child',{create:true});await child.getFileHandle('nested',{create:true});try{await dir.removeEntry('child',{recursive:false});}catch(e){print((e as Error).name);}await dir.removeEntry('child',{recursive:true});print((await dir.keys().next()).value);` +
      end
  );
  group(
    "FileSystemFileHandle",
    file,
    {
      "": `print(file instanceof window.FileSystemFileHandle,file.name);`,
      prototype: `print(Object.getPrototypeOf(file)===window.FileSystemFileHandle.prototype,file.constructor===window.FileSystemFileHandle);`,
      kind: `print(file.kind,Reflect.set(file,'kind','directory'),file.kind);`,
      createWritable: `const out=await file.createWritable();await out.write('discard');await out.abort();print((await file.getFile()).size);`,
      getFile: `const first=await file.getFile();print(first.name,first.size);const w=await file.createWritable();await w.write('stored');await w.close();print((await file.getFile()).size,await text());`
    },
    end
  );
  run(
    "FileSystemCreateWritableOptions.keepExistingData",
    writer +
      `await out.write('abc');await out.close();const keep=await file.createWritable({keepExistingData:true});await keep.seek(1);await keep.write('!');await keep.close();print(await text());` +
      end
  );
  const close = `await out.close();print(await text());` + end;
  group(
    "FileSystemWritableFileStream",
    writer,
    {
      "": `print(out instanceof window.FileSystemWritableFileStream,out instanceof window.WritableStream);await out.write('ok');`,
      prototype: `print(Object.getPrototypeOf(out)===window.FileSystemWritableFileStream.prototype,out.constructor===window.FileSystemWritableFileStream);await out.write('ok');`,
      write: `await out.write('one');await out.write(new Uint8Array([50,51]));`,
      seek: `await out.write('abc');await out.seek(1);await out.write('X');`,
      truncate: `await out.write('abcdef');await out.truncate(3);`
    },
    close
  );
  group(
    "WriteParams",
    writer + `await out.write('abc');`,
    {
      type: `await out.write({type:'seek',position:0});await out.write('X');`,
      position: `await out.write({type:'write',position:1,data:'X'});`,
      data: `await out.write({type:'write',data:new Blob(['xyz'])});`,
      size: `await out.write({type:'truncate',size:1});`
    },
    close
  );
}
