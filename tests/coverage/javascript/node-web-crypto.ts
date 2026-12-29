import type { Probes } from "../typescript/probes.ts";
// Use the pinned Node Web Crypto implementation. Only stable observations leave each fixture.
const subtle = `const s=globalThis.crypto.subtle;`;
const data = `const data=new TextEncoder().encode('abc');`;
const aes = `const key=await s.generateKey({name:'AES-GCM',length:256},true,['encrypt','decrypt']);`;
const mac = `const key=await s.generateKey({name:'HMAC',hash:'SHA-256',length:256},true,['sign','verify']);`;
const gcm = `const algorithm={name:'AES-GCM',iv:globalThis.crypto.getRandomValues(new Uint8Array(12))};`;
const pass = `const base=await s.importKey('raw',data,'PBKDF2',false,['deriveBits','deriveKey']);const params={name:'PBKDF2',hash:'SHA-256',iterations:1000,salt:new Uint8Array(16)};`;

export function webCrypto(p: Probes) {
  const run = (name: string, body: string) =>
    p.run(name, subtle + body, undefined, "", true);
  for (const [key, body] of Object.entries({
    Crypto: `print(globalThis.crypto instanceof Crypto,Object.prototype.toString.call(globalThis.crypto));`,
    "Crypto.prototype": `print(Object.getPrototypeOf(globalThis.crypto)===Crypto.prototype,globalThis.crypto.constructor===Crypto);`,
    "Crypto.randomUUID": `const x=globalThis.crypto.randomUUID();print(/^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$/.test(x),x!==globalThis.crypto.randomUUID());`,
    "Crypto.subtle": `print(s===globalThis.crypto.subtle,s instanceof SubtleCrypto);`,
    SubtleCrypto: `print(Object.prototype.toString.call(s));try{Reflect.construct(SubtleCrypto,[]);}catch(e){print((e as Error).name);}`,
    "SubtleCrypto.prototype": `print(Object.getPrototypeOf(s)===SubtleCrypto.prototype,s.constructor===SubtleCrypto);`
  })) {
    run(key, body);
  }
  for (const [key, body] of Object.entries({
    CryptoKey: `print(key instanceof CryptoKey,Object.prototype.toString.call(key));`,
    "CryptoKey.prototype": `print(Object.getPrototypeOf(key)===CryptoKey.prototype,key.constructor===CryptoKey);`,
    "CryptoKey.algorithm": `print(key.algorithm.name,(key.algorithm as AesKeyAlgorithm).length);`,
    "CryptoKey.extractable": `const hidden=await s.generateKey({name:'AES-GCM',length:128},false,['encrypt']);print(key.extractable,hidden.extractable);`,
    "CryptoKey.usages": `print(key.usages.join(','),Object.isFrozen(key.usages));`,
    "CryptoKey.type": `print(key.type,Reflect.set(key,'type','public'),key.type);`,
    "KeyAlgorithm.name": `const algorithm:KeyAlgorithm=key.algorithm;print(algorithm.name);`,
    "AesKeyAlgorithm.length": `print((key.algorithm as AesKeyAlgorithm).length,(await s.exportKey('raw',key)).byteLength*8);`
  })) {
    run(key, aes + body);
  }
  run(
    "Algorithm.name",
    data +
      `const alg:Algorithm={name:'SHA-256'};print((await s.digest(alg,data)).byteLength);alg.name='SHA-512';print((await s.digest(alg,data)).byteLength);`
  );
  run(
    "SubtleCrypto.digest",
    data +
      `const digest=await s.digest('SHA-256',data);print(Array.from(new Uint8Array(digest),x=>x.toString(16).padStart(2,'0')).join(''));`
  );
  run(
    "SubtleCrypto.generateKey",
    aes + `print(key.type,key.algorithm.name,key.usages.length);`
  );
  run(
    "SubtleCrypto.importKey",
    aes +
      `const bytes=await s.exportKey('raw',key);const copy=await s.importKey('raw',bytes,'AES-GCM',false,['decrypt']);print(copy.algorithm.name,copy.extractable,copy.usages.join(','));`
  );
  run(
    "SubtleCrypto.exportKey",
    aes +
      `const jwk=await s.exportKey('jwk',key);print(jwk.kty,jwk.alg,(await s.exportKey('raw',key)).byteLength);`
  );
  run(
    "SubtleCrypto.encrypt",
    data +
      aes +
      gcm +
      `const encrypted=await s.encrypt(algorithm,key,data);print(encrypted instanceof ArrayBuffer,encrypted.byteLength-data.byteLength);`
  );
  run(
    "SubtleCrypto.decrypt",
    data +
      aes +
      gcm +
      `const encrypted=await s.encrypt(algorithm,key,data);print(new TextDecoder().decode(await s.decrypt(algorithm,key,encrypted)));`
  );
  run(
    "SubtleCrypto.sign",
    data +
      mac +
      `const sig=await s.sign('HMAC',key,data);print(sig.byteLength,await s.verify('HMAC',key,sig,data));`
  );
  run(
    "SubtleCrypto.verify",
    data +
      mac +
      `const sig=await s.sign('HMAC',key,data);print(await s.verify('HMAC',key,sig,data),await s.verify('HMAC',key,sig,new Uint8Array([0])));`
  );
  const wrap =
    aes +
    `const kek=await s.generateKey({name:'AES-KW',length:256},false,['wrapKey','unwrapKey']);const wrapped=await s.wrapKey('raw',key,kek,'AES-KW');`;
  run(
    "SubtleCrypto.wrapKey",
    wrap + `print(wrapped instanceof ArrayBuffer,wrapped.byteLength);`
  );
  run(
    "SubtleCrypto.unwrapKey",
    wrap +
      `const copy=await s.unwrapKey('raw',wrapped,kek,'AES-KW','AES-GCM',true,['decrypt']);const raw=new Uint8Array(await s.exportKey('raw',key));const bytes=new Uint8Array(await s.exportKey('raw',copy));print(bytes.length,bytes.every((x,i)=>x===raw[i]),copy.usages.join(','));`
  );
  run(
    "SubtleCrypto.deriveBits",
    data +
      pass +
      `const bits=await s.deriveBits(params,base,256);print(bits instanceof ArrayBuffer,bits.byteLength);`
  );
  run(
    "SubtleCrypto.deriveKey",
    data +
      pass +
      `const key=await s.deriveKey(params,base,{name:'AES-GCM',length:256},false,['encrypt']);print(key.algorithm.name,key.extractable,key.usages.join(','));`
  );
}
