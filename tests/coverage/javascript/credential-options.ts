import type { secureBrowser } from "./secure-browser.ts";
// Exercise WebAuthn's JSON conversion without invoking an authenticator.
const common = `const api=window.PublicKeyCredential;const descriptor:PublicKeyCredentialDescriptorJSON={type:'public-key',id:'-_8',transports:['usb','internal']};const bytes=(source:BufferSource)=>new Uint8Array(source as ArrayBuffer).join(',');`;
const create =
  common +
  `const input:PublicKeyCredentialCreationOptionsJSON={rp:{id:'127.0.0.1',name:'Library'},user:{id:'AQID',name:'account',displayName:'Local account'},challenge:'AAEC_w',pubKeyCredParams:[{type:'public-key',alg:-7}],timeout:30000,excludeCredentials:[descriptor],authenticatorSelection:{authenticatorAttachment:'platform',residentKey:'required',requireResidentKey:true,userVerification:'preferred'},attestation:'none',hints:['client-device'],extensions:{credProps:true,largeBlob:{support:'preferred'},prf:{eval:{first:'AAE',second:'AgM'}}}};`;
const request =
  common +
  `const input:PublicKeyCredentialRequestOptionsJSON={challenge:'AwIBAA',rpId:'127.0.0.1',allowCredentials:[descriptor],timeout:15000,userVerification:'required',hints:['security-key'],extensions:{appid:'https://git.waozi.xyz/app',largeBlob:{write:'AQID'},prf:{evalByCredential:{'-_8':{first:'BAU',second:'Bgc'}}}}};`;
const created = create + `const options=api.parseCreationOptionsFromJSON(input);`;
const requested = request + `const options=api.parseRequestOptionsFromJSON(input);`;

export function credentialOptions({ run, group }: ReturnType<typeof secureBrowser>) {
  run(
    "PublicKeyCredential.parseCreationOptionsFromJSON",
    created +
      `print(bytes(options.challenge),bytes(options.user.id));try{api.parseCreationOptionsFromJSON({...input,challenge:'!'});}catch(e){print((e as Error).name);}`
  );
  run(
    "PublicKeyCredential.parseRequestOptionsFromJSON",
    requested +
      `print(bytes(options.challenge),bytes(options.allowCredentials![0].id));try{api.parseRequestOptionsFromJSON({...input,challenge:'%'});}catch(e){print((e as Error).name);}`
  );
  for (const json of [true, false]) {
    const suffix = json ? "JSON" : "";
    const creation: Record<string, string> = {
      rp: `print(options.rp.id===input.rp.id,options.rp.name);`,
      user: `print(options.user.name,bytes(options.user.id),input.user.id);`,
      challenge: `print(input.challenge,bytes(options.challenge));`,
      pubKeyCredParams: `print(options.pubKeyCredParams.length,options.pubKeyCredParams[0].alg);`,
      timeout: `print(options.timeout,options.timeout===input.timeout);`,
      excludeCredentials: `print(options.excludeCredentials!.length,bytes(options.excludeCredentials![0].id));`,
      authenticatorSelection: `print(options.authenticatorSelection!.residentKey,options.authenticatorSelection!.authenticatorAttachment);`,
      attestation: `print(options.attestation,options.attestation===input.attestation);`,
      extensions: `print(options.extensions!.credProps,options.extensions!.largeBlob!.support);`
    };
    const retrieval: Record<string, string> = {
      allowCredentials: `print(bytes(options.allowCredentials![0].id),options.allowCredentials![0].type);`,
      challenge: `print(input.challenge,bytes(options.challenge));`,
      extensions: `print(bytes(options.extensions!.largeBlob!.write!),options.extensions!.appid===input.extensions!.appid);`,
      rpId: `print(options.rpId===input.rpId,options.rpId!.length>0);`,
      timeout: `print(options.timeout,options.timeout===input.timeout);`,
      userVerification: `print(options.userVerification,options.userVerification===input.userVerification);`
    };
    if (json) {
      creation.hints = `print(input.hints!.join(','),Reflect.get(options,'hints').join(','));`;
      retrieval.hints = creation.hints;
    }
    const convert = (source: string) =>
      json
        ? source.replace(
            "FromJSON(input)",
            "FromJSON(JSON.parse(JSON.stringify(input)))"
          )
        : source;
    group("PublicKeyCredentialCreationOptions" + suffix, convert(created), creation);
    group("PublicKeyCredentialRequestOptions" + suffix, convert(requested), retrieval);
    group(
      "PublicKeyCredentialDescriptor" + suffix,
      convert(requested) + `const item=options.allowCredentials![0];`,
      {
        type: `print(item.type,item.type===descriptor.type);`,
        id: `print(descriptor.id,bytes(item.id));`,
        transports: `print(item.transports!.join(','),item.transports!==descriptor.transports);`
      }
    );
    const user: Record<string, string> = {
      displayName: `print(options.user.displayName,options.user.displayName===input.user.displayName);`,
      id: `print(bytes(options.user.id),input.user.id);`
    };
    if (json) {
      user.name = `print(options.user.name,options.user.name===input.user.name);`;
    }
    group("PublicKeyCredentialUserEntity" + suffix, convert(created), user);
    const registration = convert(created) + `const ext=options.extensions!;`;
    const sign = convert(requested) + `const ext=options.extensions!;`;
    group("AuthenticationExtensionsClientInputs" + suffix, registration, {
      credProps: `print(ext.credProps);`,
      largeBlob: `print(ext.largeBlob!.support);`,
      prf: `print(bytes(ext.prf!.eval!.first));`
    });
    run(
      "AuthenticationExtensionsClientInputs" + suffix + ".appid",
      sign + `print(ext.appid==='https://git.waozi.xyz/app');`
    );
    run(
      "AuthenticationExtensionsLargeBlobInputs" + suffix + ".support",
      registration +
        `print(input.extensions!.largeBlob!.support,ext.largeBlob!.support);`
    );
    run(
      "AuthenticationExtensionsLargeBlobInputs" + suffix + ".write",
      sign + `print(input.extensions!.largeBlob!.write,bytes(ext.largeBlob!.write!));`
    );
    run(
      "AuthenticationExtensionsLargeBlobInputs" + suffix + ".read",
      convert(requested.replace("write:'AQID'", "read:true")) +
        `print(options.extensions!.largeBlob!.read,options.extensions!.largeBlob!.write===undefined);`
    );
    run(
      "AuthenticationExtensionsPRFInputs" + suffix + ".eval",
      registration + `print(bytes(ext.prf!.eval!.first),bytes(ext.prf!.eval!.second!));`
    );
    run(
      "AuthenticationExtensionsPRFInputs" + suffix + ".evalByCredential",
      sign +
        `const byId=ext.prf!.evalByCredential!;print(Object.keys(byId).join(','),bytes(byId[descriptor.id].first));`
    );
    group("AuthenticationExtensionsPRFValues" + suffix, registration, {
      first: `print(bytes(ext.prf!.eval!.first),input.extensions!.prf!.eval!.first);`,
      second: `print(bytes(ext.prf!.eval!.second!),input.extensions!.prf!.eval!.second);`
    });
  }
  run(
    "PublicKeyCredentialEntity.name",
    created + `print(options.user.name,options.rp.name);`
  );
  run(
    "PublicKeyCredentialRpEntity.id",
    created + `print(options.rp.id==='127.0.0.1');`
  );
  group(
    "PublicKeyCredentialParameters",
    created + `const param=options.pubKeyCredParams[0];`,
    {
      alg: `print(param.alg,param.alg===input.pubKeyCredParams[0].alg);`,
      type: `print(param.type,param.type===input.pubKeyCredParams[0].type);`
    }
  );
  for (const field of [
    "authenticatorAttachment",
    "residentKey",
    "requireResidentKey",
    "userVerification"
  ]) {
    run(
      "AuthenticatorSelectionCriteria." + field,
      created +
        `print(options.authenticatorSelection!.${field},input.authenticatorSelection!.${field});`
    );
  }
}
