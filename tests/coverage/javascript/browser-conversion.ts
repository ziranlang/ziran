import type { secureBrowser } from "./secure-browser.ts";

export function browserConversion({ group }: ReturnType<typeof secureBrowser>) {
  // Conversion occurs before the aborted signal is handled. No authenticator is contacted.
  const auth: Record<string, string> = {};
  for (const [field, value] of Object.entries({
    credentialProtectionPolicy: "'userVerificationRequired'",
    enforceCredentialProtectionPolicy: "true",
    hmacCreateSecret: "true",
    minPinLength: "true"
  })) {
    auth[field] =
      `const extensions:AuthenticationExtensionsClientInputs={get ${field}(){reads++;return ${value};}};`;
  }
  group(
    "AuthenticationExtensionsClientInputs",
    `let reads=0;const signal=window.AbortSignal.abort();`,
    auth,
    `const publicKey:PublicKeyCredentialCreationOptions={rp:{name:'Library'},user:{id:new Uint8Array([1]),name:'local',displayName:'Local'},challenge:new Uint8Array(32),pubKeyCredParams:[{type:'public-key',alg:-7}],extensions};try{await window.navigator.credentials.create({signal,publicKey});}catch(e){print(reads,e===signal.reason,(e as Error).name);}`
  );
  // Cross-origin scripts cannot be installed. Check dictionary conversion and rejection.
  group(
    "RegistrationOptions",
    `let reads=0;const workers=window.parent.navigator.serviceWorker;`,
    {
      scope: `const options:RegistrationOptions={get scope(){reads++;return '/probe/';}};`,
      type: `const options:RegistrationOptions={get type(){reads++;return 'module' as const;}};`,
      updateViaCache: `const options:RegistrationOptions={get updateViaCache(){reads++;return 'none' as const;}};`
    },
    `try{await workers.register('https://git.waozi.xyz/probe.js',options);}catch(e){print(reads,(e as Error).name);}`
  );
  // The first two enum fields are converted before WebIDL checks the device brand.
  group(
    "GPUCanvasConfiguration",
    `const canvas=window.document.createElement('canvas');const ctx=canvas.getContext('webgpu') as GPUCanvasContext;let reads=0;`,
    {
      alphaMode: `const options={get alphaMode(){reads++;return 'invalid';}};`,
      colorSpace: `const options={get colorSpace(){reads++;return 'invalid';}};`,
      device: `const options={get device(){reads++;return canvas;}};`
    },
    `try{ctx.configure(options as unknown as GPUCanvasConfiguration);}catch(e){print(reads,(e as Error).name,ctx.getConfiguration()===null);}`
  );
}
