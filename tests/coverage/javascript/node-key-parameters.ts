import type { Probes } from "../typescript/probes.ts";
// Exercise Web Crypto dictionaries with real keys and round trips. Never print key data.
const aes = `const data=new Uint8Array([1,2,3]);`;
const ec = `const alg={name:'ECDSA',namedCurve:'P-256'};const pair=await s.generateKey(alg,true,['sign','verify']);`;
const rsa = `const alg={name:'RSA-PSS',modulusLength:2048,publicExponent:new Uint8Array([1,0,1]),hash:'SHA-256'};const pair=await s.generateKey(alg,true,['sign','verify']);`;
const hmac = `const alg={name:'HMAC',hash:'SHA-384',length:256};const key=await s.generateKey(alg,true,['sign']);`;
const random = `globalThis.crypto.getRandomValues`;

export function keyParameters(p: Probes) {
  const run = (name: string, body: string) =>
    p.run(name, `const s=globalThis.crypto.subtle;` + body, undefined, "", true);
  for (const [name, mode, opts] of [
    ["AesCbcParams.iv", "AES-CBC", `iv:${random}(new Uint8Array(16))`],
    [
      "AesCtrParams.counter",
      "AES-CTR",
      `counter:${random}(new Uint8Array(16)),length:64`
    ],
    [
      "AesCtrParams.length",
      "AES-CTR",
      `counter:${random}(new Uint8Array(16)),length:32`
    ],
    ["AesGcmParams.iv", "AES-GCM", `iv:${random}(new Uint8Array(12))`],
    [
      "AesGcmParams.additionalData",
      "AES-GCM",
      `iv:${random}(new Uint8Array(12)),additionalData:new Uint8Array([7,8])`
    ],
    [
      "AesGcmParams.tagLength",
      "AES-GCM",
      `iv:${random}(new Uint8Array(12)),tagLength:128`
    ]
  ]) {
    const [type, key] = name.split(".");
    run(
      name,
      aes +
        `const key=await s.generateKey({name:'${mode}',length:256},false,['encrypt','decrypt']);const opts:${type}={name:'${mode}',${opts}};const encoded=await s.encrypt(opts,key,data);const decoded=await s.decrypt(opts,key,encoded);print(${["tagLength", "length"].includes(key) ? `opts.${key}` : `opts.${key}!.byteLength`},encoded.byteLength,new Uint8Array(decoded).join(','));`
    );
  }
  run(
    "AesKeyGenParams.length",
    `for(const length of [128,160,192,256]){
      const p:AesKeyGenParams={name:'AES-GCM',length};
      let key:CryptoKey;
      try {key=await s.generateKey(p,true,['encrypt']);}
      catch(error){
        if((length!==160 && length!==192) || (error as Error).name!=='OperationError') throw error;
        print(length,(error as Error).name);continue;
      }
      if(length===160) throw Error("Accepted invalid AES key length");
      print(length,(await s.exportKey('raw',key)).byteLength);
    }`
  );
  // Node supports AES-192, while Chromium rejects it. Measure both independently.
  p.programs[p.programs.length - 1].portableBrowserReference = true;
  const base = `const material=${random}(new Uint8Array(32));const salt=${random}(new Uint8Array(16));`;
  for (const [type, name, fields, keys] of [
    [
      "HkdfParams",
      "HKDF",
      `hash:'SHA-256',salt,info:new Uint8Array([3,4])`,
      "hash salt info"
    ],
    [
      "Pbkdf2Params",
      "PBKDF2",
      `hash:'SHA-256',salt,iterations:1000`,
      "hash salt iterations"
    ]
  ]) {
    for (const field of keys.split(" ")) {
      const second: Record<string, string> = {
        hash: `'SHA-384'`,
        salt: `new Uint8Array(20)`,
        info: `new Uint8Array([5,6])`,
        iterations: "2000"
      };
      run(
        type + "." + field,
        base +
          `const key=await s.importKey('raw',material,'${name}',false,['deriveBits']);const opts:${type}={name:'${name}',${fields}};const first=new Uint8Array(await s.deriveBits(opts,key,256));opts.${field}=${second[field]};const next=new Uint8Array(await s.deriveBits(opts,key,256));print(first.length,next.length,first.some((v,i)=>v!==next[i]));`
      );
    }
  }
  run(
    "AesDerivedKeyParams.length",
    base +
      `const key=await s.importKey('raw',material,'HKDF',false,['deriveKey']);for(const length of [128,256]){const params:AesDerivedKeyParams={name:'AES-GCM',length};const result=await s.deriveKey({name:'HKDF',salt,hash:'SHA-256',info:new Uint8Array([3])},key,params,false,['encrypt']);print((result.algorithm as AesKeyAlgorithm).length);}`
  );
  for (const field of ["hash", "length"]) {
    const read = `print((key.algorithm as HmacKeyAlgorithm).${field}${field === "hash" ? ".name" : ""});`;
    run("HmacKeyAlgorithm." + field, hmac + read);
    run(
      "HmacKeyGenParams." + field,
      `const params:HmacKeyGenParams={name:'HMAC',hash:'SHA-512',length:512};const key=await s.generateKey(params,true,['sign']);` +
        read
    );
    run(
      "HmacImportParams." + field,
      base +
        `const params:HmacImportParams={name:'HMAC',hash:'SHA-256',length:256};const key=await s.importKey('raw',material,params,false,['verify']);` +
        read
    );
  }
  for (const key of ["publicKey", "privateKey"]) {
    run(
      "CryptoKeyPair." + key,
      ec + `print(pair.${key}.type,pair.${key}.usages.join(','));`
    );
  }
  run(
    "EcKeyAlgorithm.namedCurve",
    ec +
      `print((pair.privateKey.algorithm as EcKeyAlgorithm).namedCurve,(pair.publicKey.algorithm as EcKeyAlgorithm).namedCurve);`
  );
  run(
    "EcKeyGenParams.namedCurve",
    `const params:EcKeyGenParams={name:'ECDSA',namedCurve:'P-384'};const pair=await s.generateKey(params,true,['sign','verify']);print((await s.exportKey('jwk',pair.publicKey)).crv);`
  );
  run(
    "EcKeyImportParams.namedCurve",
    ec +
      `const bytes=await s.exportKey('spki',pair.publicKey);const params:EcKeyImportParams={name:'ECDSA',namedCurve:'P-256'};const copy=await s.importKey('spki',bytes,params,true,['verify']);print((copy.algorithm as EcKeyAlgorithm).namedCurve);`
  );
  run(
    "EcdsaParams.hash",
    ec +
      aes +
      `const params:EcdsaParams={name:'ECDSA',hash:'SHA-256'};const sig=await s.sign(params,pair.privateKey,data);print(sig.byteLength,await s.verify(params,pair.publicKey,sig,data));`
  );
  run(
    "EcdhKeyDeriveParams.public",
    `const alg={name:'ECDH',namedCurve:'P-256'};const a=await s.generateKey(alg,false,['deriveBits']);const b=await s.generateKey(alg,false,['deriveBits']);const left:EcdhKeyDeriveParams={name:'ECDH',public:b.publicKey};const right:EcdhKeyDeriveParams={name:'ECDH',public:a.publicKey};const x=new Uint8Array(await s.deriveBits(left,a.privateKey,256));const y=new Uint8Array(await s.deriveBits(right,b.privateKey,256));print(x.length,x.every((v,i)=>y[i]===v));`
  );
  for (const field of ["modulusLength", "publicExponent", "hash"]) {
    const read =
      field === "hash"
        ? "hash.name"
        : field === "publicExponent"
          ? "publicExponent.join(',')"
          : "modulusLength";
    run(
      (field === "hash" ? "RsaHashedKeyAlgorithm." : "RsaKeyAlgorithm.") + field,
      rsa + `print((pair.publicKey.algorithm as RsaHashedKeyAlgorithm).${read});`
    );
    run(
      (field === "hash" ? "RsaHashedKeyGenParams." : "RsaKeyGenParams.") + field,
      rsa +
        `const jwk=await s.exportKey('jwk',pair.publicKey);print(${field === "hash" ? "jwk.alg" : field === "publicExponent" ? "jwk.e==='AQAB'" : "jwk.n!.length"});`
    );
  }
  run(
    "RsaHashedImportParams.hash",
    rsa +
      `const bytes=await s.exportKey('spki',pair.publicKey);const params:RsaHashedImportParams={name:'RSA-PSS',hash:'SHA-384'};const key=await s.importKey('spki',bytes,params,false,['verify']);print((key.algorithm as RsaHashedKeyAlgorithm).hash.name);`
  );
  run(
    "RsaPssParams.saltLength",
    rsa +
      aes +
      `const params:RsaPssParams={name:'RSA-PSS',saltLength:32};const sig=await s.sign(params,pair.privateKey,data);print(await s.verify(params,pair.publicKey,sig,data));`
  );
  run(
    "RsaOaepParams.label",
    rsa
      .replace("RSA-PSS", "RSA-OAEP")
      .replace("'sign','verify'", "'encrypt','decrypt'") +
      aes +
      `const params:RsaOaepParams={name:'RSA-OAEP',label:new Uint8Array([5,6])};const bytes=await s.encrypt(params,pair.publicKey,data);print(new Uint8Array(await s.decrypt(params,pair.privateKey,bytes)).join(','));`
  );
  run(
    "JsonWebKey.use",
    hmac +
      `const jwk=await s.exportKey('jwk',key);jwk.use='sig';const copy=await s.importKey('jwk',jwk,alg,true,['sign']);print(copy.type,copy.usages.join(','));jwk.use='enc';try{await s.importKey('jwk',jwk,alg,true,['sign']);}catch(e){print((e as Error).name);}`
  );
  for (const [setup, fields, usage] of [
    [hmac, "alg ext k key_ops kty", "sign"],
    [ec, "crv d x y", "sign"],
    [rsa, "dp dq e n p q qi", "sign"]
  ]) {
    for (const field of fields.split(" ")) {
      const target = setup === hmac ? "key" : "pair.privateKey";
      run(
        "JsonWebKey." + field,
        setup +
          `const jwk=await s.exportKey('jwk',${target});const copy=await s.importKey('jwk',jwk,alg,true,['${usage}']);const out=await s.exportKey('jwk',copy);print(typeof jwk.${field},jwk.${field}!==undefined,JSON.stringify(jwk.${field})===JSON.stringify(out.${field}));`
      );
      // A name ending in .d would make the emitted fixture a declaration file.
      if (field === "d") {
        p.programs[p.programs.length - 1].id = "run-JsonWebKey.d-roundtrip";
      }
    }
  }
  // Dictionary conversion precedes key validation. The control lacks key bytes,
  // so it reaches DataError. Each getter must instead propagate its own error.
  for (const field of ["oth", "d", "r", "t"]) {
    const member =
      field === "oth"
        ? `get oth():RsaOtherPrimesInfo[]{reads++;throw marker;}`
        : `oth:[{get ${field}():string{reads++;throw marker;}}]`;
    run(
      field === "oth" ? "JsonWebKey.oth" : "RsaOtherPrimesInfo." + field,
      `const algorithm={name:'HMAC',hash:'SHA-256'};
try{await s.importKey('jwk',{kty:'oct'},algorithm,false,['verify']);}catch(error){print((error as Error).name);}
const marker=new Error('conversion');let reads=0;
const input={kty:'oct',${member}};
try{await s.importKey('jwk',input,algorithm,false,['verify']);}catch(error){print(error===marker,reads);}`
    );
    if (field === "d") {
      p.programs[p.programs.length - 1].id = "run-RsaOtherPrimesInfo.d-conversion";
    }
  }
}
