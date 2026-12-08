// Prints the browser half of the interop fixtures as JSON: an ML-DSA-44
// signature and an ML-KEM-768 encapsulation made by the pinned
// @noble/post-quantum provider, under the key pairs and message of the
// imported fixtures. Run from the repository root with
// `node modules/oqs/tests/generate-web.ts` and merge the output into
// fixtures.ts (noble fields only; native fields come from generate.ts).
import { prepare } from "../web.ts";
import {
  dsa_public_key,
  dsa_secret_key,
  kem_public_key,
  kem_secret_key,
  message
} from "./fixtures.ts";

const host = prepare();

function invoke(request: object): any {
  const response = JSON.parse(host.call(JSON.stringify(request)));
  if (response.ok !== true) {
    throw Error(response.error);
  }
  return response;
}

const signature = invoke({
  op: "ml_dsa_44_sign",
  secret_key: dsa_secret_key,
  message: message
}).signature;
const encapsulated = invoke({
  op: "ml_kem_768_encapsulate",
  public_key: kem_public_key
});
if (signature.length !== 4840) {
  throw Error("signature length");
}
if (
  encapsulated.ciphertext.length !== 2176 ||
  encapsulated.shared_secret.length !== 64
) {
  throw Error("encapsulation length");
}

// The signature must verify under the fixture public key before it is pinned.
const verified = invoke({
  op: "ml_dsa_44_verify",
  public_key: dsa_public_key,
  message: message,
  signature: signature
});
if (verified.valid !== true) {
  throw Error("signature does not verify");
}

// The encapsulation must decapsulate under the fixture secret key.
const shared = invoke({
  op: "ml_kem_768_decapsulate",
  ciphertext: encapsulated.ciphertext,
  secret_key: kem_secret_key
}).shared_secret;
if (shared !== encapsulated.shared_secret) {
  throw Error("decapsulation mismatch");
}

console.log(
  JSON.stringify({
    noble_signature: signature,
    noble_ciphertext: encapsulated.ciphertext,
    noble_shared_secret: encapsulated.shared_secret
  })
);

host.dispose();
