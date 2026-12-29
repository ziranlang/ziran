import type { secureBrowser } from "./secure-browser.ts";

const start = `const credentials=window.navigator.credentials;`;
// Only construct an in-memory object. Never store it or retrieve existing credentials.
const credential = `const item:Credential=Reflect.construct(Reflect.get(window,'PasswordCredential'),[{id:'local',password:window.crypto.randomUUID()}]);`;
const aborted = `const controller=new window.AbortController();controller.abort(new window.DOMException('cancelled','AbortError'));const signal=controller.signal;`;
const observe = `try{await result;}catch(e){print((e as Error).name,e===signal.reason);}`;

export function credentialContainers({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "Navigator.credentials",
    start +
      `print(credentials===window.navigator.credentials,credentials instanceof window.CredentialsContainer);`
  );
  group("Credential", credential, {
    "": `print(item instanceof window.Credential,item.type);`,
    prototype: `print(window.Credential.prototype.isPrototypeOf(item),Object.getPrototypeOf(Object.getPrototypeOf(item))===window.Credential.prototype);`,
    id: `print(item.id,item.id==='local');`,
    type: `print(item.type,item.type==='password');`
  });
  group("CredentialsContainer", start, {
    "": `print(credentials instanceof window.CredentialsContainer,credentials===window.navigator.credentials);`,
    prototype: `print(Object.getPrototypeOf(credentials)===window.CredentialsContainer.prototype,credentials.constructor===window.CredentialsContainer);`,
    create: aborted + `const result=credentials.create({signal});` + observe,
    get: aborted + `const result=credentials.get({signal});` + observe
  });
  const create =
    start +
    aborted +
    `const publicKey:PublicKeyCredentialCreationOptions={rp:{name:'Local'},user:{id:new Uint8Array([1]),name:'local',displayName:'Local'},challenge:new Uint8Array([2]),pubKeyCredParams:[{type:'public-key',alg:-7}]};`;
  const get =
    start +
    aborted +
    `const publicKey:PublicKeyCredentialRequestOptions={challenge:new Uint8Array([1,2,3])};`;
  group(
    "CredentialCreationOptions",
    create,
    {
      publicKey: `let reads=0;const result=credentials.create({get publicKey(){reads++;return publicKey;},signal});print(reads);`,
      signal: `const result=credentials.create({signal});`
    },
    observe
  );
  group(
    "CredentialRequestOptions",
    get,
    {
      publicKey: `let reads=0;const result=credentials.get({get publicKey(){reads++;return publicKey;},signal});print(reads);`,
      signal: `const result=credentials.get({signal});`,
      mediation: `let reads=0;const result=credentials.get({get mediation(){reads++;return 'conditional' as const;},publicKey,signal});print(reads);`
    },
    observe
  );
  group("PublicKeyCredential", `const api=window.PublicKeyCredential;`, {
    getClientCapabilities: `const result=await api.getClientCapabilities();print(typeof result,Object.keys(result).length>0,Object.values(result).every(v=>typeof v==='boolean'));`,
    isConditionalMediationAvailable: `const available=await api.isConditionalMediationAvailable();print(typeof available,available===await api.isConditionalMediationAvailable());`,
    isUserVerifyingPlatformAuthenticatorAvailable: `const available=await api.isUserVerifyingPlatformAuthenticatorAvailable();print(typeof available,available===await api.isUserVerifyingPlatformAuthenticatorAvailable());`
  });
}
