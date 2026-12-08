// Prints the native half of the interop fixtures as JSON: one ML-DSA-44 key
// pair and signature, one ML-KEM-768 key pair and encapsulation, over a fixed
// binary message. Run from the repository root with
// `./ziran run modules/oqs/tests/generate.ts` and merge the output into
// fixtures.ts (native fields only; browser fields come from generate-web.ts).
import { print } from "ziran";
import { encodeHex } from "../../bytes/hex";
import {
  mlDsa44KeyPair,
  mlDsa44Sign,
  mlKem768KeyPair,
  mlKem768Encapsulate
} from "../keys";

// Fixed binary message: 96 bytes with NUL, high bytes and ASCII mixed in.
function message(): number[] {
  const bytes: number[] = [];
  for (let i = 0; i < 96; i++) {
    bytes.push((i * 7 + 11) & 255);
  }
  bytes[0] = 0;
  bytes[1] = 255;
  bytes[2] = 65;
  bytes[3] = 200;
  return bytes;
}

function run(): string | undefined {
  const dsa = mlDsa44KeyPair();
  if (dsa === undefined) {
    return undefined;
  }
  const kem = mlKem768KeyPair();
  if (kem === undefined) {
    return undefined;
  }
  const bytes = message();
  const signature = mlDsa44Sign(dsa.secret_key, bytes);
  if (signature === undefined) {
    return undefined;
  }
  const encapsulated = mlKem768Encapsulate(kem.public_key);
  if (encapsulated === undefined) {
    return undefined;
  }
  return JSON.stringify({
    dsa_public_key: encodeHex(dsa.public_key),
    dsa_secret_key: encodeHex(dsa.secret_key),
    kem_public_key: encodeHex(kem.public_key),
    kem_secret_key: encodeHex(kem.secret_key),
    message: encodeHex(bytes),
    native_signature: encodeHex(signature),
    native_ciphertext: encodeHex(encapsulated.ciphertext),
    native_shared_secret: encodeHex(encapsulated.shared_secret)
  });
}

const text = run();
if (text === undefined) {
  print("GENERATION FAILED\n");
} else {
  print(text + "\n");
}
