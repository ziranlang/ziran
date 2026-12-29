import type { secureBrowser } from "./secure-browser.ts";
// Borrow operations across same-origin realms. A password credential cannot expose
// authenticator data, and a payment request cannot be used as a payment response.
// These checks cover receiver rejection only. No credential is stored or payment shown.
const credential = `const receiver:Credential=Reflect.construct(Reflect.get(window,'PasswordCredential'),[{id:'local',password:window.crypto.randomUUID()}]);print(receiver instanceof window.Credential,receiver.type);`;
const payment = `const receiver=new window.PaymentRequest([{supportedMethods:'basic-card'}],{id:'local',total:{label:'Total',amount:{currency:'USD',value:'1.00'}}});print(receiver instanceof window.PaymentRequest,receiver.id);`;
const child = `const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);try{const other=frame.contentWindow as Window & typeof globalThis;`;
const observe = `let returned=false;try{const result=Reflect.apply(operation,receiver,args);returned=true;await result;throw Error('Unexpected receiver accepted');}catch(e){print(returned,e instanceof other.TypeError,e instanceof window.TypeError,(e as Error).name);}}finally{frame.remove();}`;

export function sensitiveReceivers({ run }: ReturnType<typeof secureBrowser>) {
  function check(
    owner: string,
    setup: string,
    getters: string[],
    methods: Record<string, string>
  ) {
    const begin = setup + child + `const proto=other.${owner}.prototype;`;
    for (const key of getters) {
      run(
        owner + "." + key,
        begin +
          `const operation=Object.getOwnPropertyDescriptor(proto,'${key}')!.get!;const args:unknown[]=[];` +
          observe
      );
    }
    for (const [key, args] of Object.entries(methods)) {
      run(
        owner + "." + key,
        begin + `const operation=proto.${key};const args:unknown[]=[${args}];` + observe
      );
    }
  }
  check(
    "PublicKeyCredential",
    credential,
    ["authenticatorAttachment", "rawId", "response"],
    { getClientExtensionResults: "", toJSON: "" }
  );
  check("DigitalCredential", credential, ["data", "protocol"], { toJSON: "" });
  check("AuthenticatorResponse", credential, ["clientDataJSON"], {});
  check(
    "AuthenticatorAssertionResponse",
    credential,
    ["authenticatorData", "signature", "userHandle"],
    {}
  );
  check("AuthenticatorAttestationResponse", credential, ["attestationObject"], {
    getAuthenticatorData: "",
    getPublicKey: "",
    getPublicKeyAlgorithm: "",
    getTransports: ""
  });
  check(
    "PaymentResponse",
    payment,
    [
      "details",
      "methodName",
      "onpayerdetailchange",
      "payerEmail",
      "payerName",
      "payerPhone",
      "requestId",
      "shippingAddress",
      "shippingOption"
    ],
    { complete: "'fail'", retry: "{error:'invalid'}", toJSON: "" }
  );
  check(
    "PaymentAddress",
    payment,
    [
      "addressLine",
      "city",
      "country",
      "dependentLocality",
      "organization",
      "phone",
      "postalCode",
      "recipient",
      "region",
      "sortingCode"
    ],
    { toJSON: "" }
  );
  run(
    "CredentialsContainer.store",
    child +
      `const container=other.navigator.credentials;const input=window.navigator.credentials;let returned=false;try{const result=Reflect.apply(container.store,container,[input]);returned=true;await result;throw Error('Expected a credential argument');}catch(e){print(returned,e instanceof other.TypeError,e instanceof window.TypeError,(e as Error).name);}}finally{frame.remove();}`
  );
}
