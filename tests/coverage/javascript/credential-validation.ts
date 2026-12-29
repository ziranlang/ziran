import type { secureBrowser } from "./secure-browser.ts";
// Deliberately malformed identifiers must be rejected before any authenticator operation.
export function credentialValidation({ run }: ReturnType<typeof secureBrowser>) {
  const cases = [
    [
      "signalUnknownCredential",
      "UnknownCredentialOptions",
      { rpId: "127.0.0.1", credentialId: "!" }
    ],
    [
      "signalAllAcceptedCredentials",
      "AllAcceptedCredentialsOptions",
      { rpId: "127.0.0.1", userId: "!", allAcceptedCredentialIds: ["?"] }
    ],
    [
      "signalCurrentUserDetails",
      "CurrentUserDetailsOptions",
      { rpId: "127.0.0.1", userId: "!", name: "local", displayName: "Local" }
    ]
  ] as const;
  for (const [method, owner, values] of cases) {
    const setup = `const options:${owner}=${JSON.stringify(values)};`;
    const observe = `try{await pending;}catch(e){print((e as Error).name);}`;
    run(
      "PublicKeyCredential." + method,
      setup + `const pending=window.PublicKeyCredential.${method}(options);` + observe
    );
    for (const field of Object.keys(values)) {
      run(
        owner + "." + field,
        setup +
          `let reads=0;const pending=window.PublicKeyCredential.${method}({...options,get ${field}(){reads++;return options.${field};}});print(reads);` +
          observe
      );
    }
  }
}
