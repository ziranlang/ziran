// Guest checks for the oqs module against the real native liboqs service,
// including the pinned native/browser interoperability fixtures. Run from the
// repository root with `./ziran run modules/oqs/tests/check.ts`; every FAIL
// line names a broken expectation.
import { print } from "ziran";
import { decodeHex } from "../../bytes/hex";
import {
  mlDsa44KeyPair,
  mlDsa44Sign,
  mlDsa44Verify,
  mlKem768KeyPair,
  mlKem768Encapsulate,
  mlKem768Decapsulate,
  randomBytes,
  cleanse,
  mlDsa44PublicKeyBytes,
  mlDsa44SecretKeyBytes,
  mlDsa44SignatureBytes,
  mlKem768PublicKeyBytes,
  mlKem768SecretKeyBytes,
  mlKem768CiphertextBytes,
  mlKem768SharedSecretBytes
} from "../keys";
import {
  dsa_public_key,
  dsa_secret_key,
  kem_public_key,
  kem_secret_key,
  message,
  native_signature,
  native_ciphertext,
  native_shared_secret,
  noble_signature,
  noble_ciphertext,
  noble_shared_secret
} from "./fixtures";

let failures = 0;
let checks = 0;

function expect(ok: boolean, what: string): void {
  checks += 1;
  if (!ok) {
    failures += 1;
    print("FAIL " + what + "\n");
  }
}

function equal(a: number[], b: number[]): boolean {
  if (a.length !== b.length) {
    return false;
  }
  for (let i = 0; i < a.length; i++) {
    if (a[i] !== b[i]) {
      return false;
    }
  }
  return true;
}

// The guest subset has no slice method, so tests copy and cut by hand.
function copy(bytes: number[]): number[] {
  const out: number[] = [];
  for (let i = 0; i < bytes.length; i++) {
    out.push(bytes[i]);
  }
  return out;
}

function head(bytes: number[], count: number): number[] {
  const out: number[] = [];
  for (let i = 0; i < count && i < bytes.length; i++) {
    out.push(bytes[i]);
  }
  return out;
}

function flip(bytes: number[]): number[] {
  const out = copy(bytes);
  out[out.length - 1] = (out[out.length - 1] + 1) & 255;
  return out;
}

function binaryMessage(): number[] {
  const bytes: number[] = [];
  for (let i = 0; i < 300; i++) {
    bytes.push((i * 31 + 7) & 255);
  }
  bytes[0] = 0;
  bytes[1] = 255;
  bytes[2] = 0;
  bytes[3] = 65;
  bytes[4] = 200;
  return bytes;
}

function run(): number {
  expect(
    mlDsa44PublicKeyBytes === 1312 &&
      mlDsa44SecretKeyBytes === 2560 &&
      mlDsa44SignatureBytes === 2420 &&
      mlKem768PublicKeyBytes === 1184 &&
      mlKem768SecretKeyBytes === 2400 &&
      mlKem768CiphertextBytes === 1088 &&
      mlKem768SharedSecretBytes === 32,
    "constants match the original module"
  );

  // Fresh ML-DSA-44 key pair, empty and binary messages, tamper rejection.
  const dsa = mlDsa44KeyPair();
  expect(dsa !== undefined, "ML-DSA-44 key pair");
  if (dsa !== undefined) {
    expect(dsa.public_key.length === mlDsa44PublicKeyBytes, "public key length");
    expect(dsa.secret_key.length === mlDsa44SecretKeyBytes, "secret key length");
    const empty = mlDsa44Sign(dsa.secret_key, []);
    expect(
      empty !== undefined && empty.length === mlDsa44SignatureBytes,
      "empty message signature"
    );
    const emptyValid =
      empty === undefined ? false : mlDsa44Verify(dsa.public_key, [], empty);
    expect(emptyValid === true, "empty message verifies");
    const bytes = binaryMessage();
    const signature = mlDsa44Sign(dsa.secret_key, bytes);
    expect(
      signature !== undefined && signature.length === mlDsa44SignatureBytes,
      "binary message signature"
    );
    const valid =
      signature === undefined ? false : mlDsa44Verify(dsa.public_key, bytes, signature);
    expect(valid === true, "binary message verifies");
    if (signature !== undefined) {
      const tampered = flip(signature);
      expect(
        mlDsa44Verify(dsa.public_key, bytes, tampered) === false,
        "altered signature rejected"
      );
      const changed = copy(bytes);
      changed[50] = (changed[50] + 1) & 255;
      expect(
        mlDsa44Verify(dsa.public_key, changed, signature) === false,
        "changed message rejected"
      );
    }
    expect(
      mlDsa44Verify(dsa.public_key, bytes, []) === false,
      "empty signature invalid"
    );
    expect(
      mlDsa44Verify([], bytes, signature === undefined ? [] : signature) === false,
      "short public key invalid"
    );
    expect(
      signature === undefined ||
        mlDsa44Verify(dsa.public_key, bytes, head(signature, signature.length - 1)) ===
          false,
      "short signature invalid"
    );
    expect(mlDsa44Sign([], bytes) === undefined, "short secret key refused");
    expect(
      mlDsa44Sign(dsa.secret_key, []) !== undefined,
      "empty message still signable"
    );
  }

  // Fresh ML-KEM-768 exchange with implicit rejection on altered ciphertext.
  const kem = mlKem768KeyPair();
  expect(kem !== undefined, "ML-KEM-768 key pair");
  if (kem !== undefined) {
    expect(kem.public_key.length === mlKem768PublicKeyBytes, "KEM public key length");
    expect(kem.secret_key.length === mlKem768SecretKeyBytes, "KEM secret key length");
    const encapsulated = mlKem768Encapsulate(kem.public_key);
    expect(encapsulated !== undefined, "encapsulation");
    if (encapsulated !== undefined) {
      expect(
        encapsulated.ciphertext.length === mlKem768CiphertextBytes,
        "ciphertext length"
      );
      expect(
        encapsulated.shared_secret.length === mlKem768SharedSecretBytes,
        "shared secret length"
      );
      const shared = mlKem768Decapsulate(encapsulated.ciphertext, kem.secret_key);
      expect(
        shared !== undefined && equal(shared, encapsulated.shared_secret),
        "decapsulation matches"
      );
      const rejected = mlKem768Decapsulate(
        flip(encapsulated.ciphertext),
        kem.secret_key
      );
      expect(
        rejected !== undefined &&
          rejected.length === mlKem768SharedSecretBytes &&
          !equal(rejected, encapsulated.shared_secret),
        "altered ciphertext implicitly rejected"
      );
      expect(
        mlKem768Decapsulate(head(encapsulated.ciphertext, 1087), kem.secret_key) ===
          undefined,
        "short ciphertext refused"
      );
      expect(
        mlKem768Decapsulate(encapsulated.ciphertext, []) === undefined,
        "short KEM secret refused"
      );
    }
    expect(mlKem768Encapsulate([]) === undefined, "encapsulation refuses short key");
  }

  // Secure random bytes and cleansing.
  const first = randomBytes(32);
  const second = randomBytes(32);
  expect(first !== undefined && first.length === 32, "random bytes length");
  expect(
    second !== undefined && !equal(first === undefined ? [] : first, second),
    "random bytes differ"
  );
  expect(
    randomBytes(0) === undefined &&
      randomBytes(-1) === undefined &&
      randomBytes(1.5) === undefined,
    "random count bounds"
  );
  const secret: number[] = [];
  for (let i = 0; i < 16; i++) {
    secret.push(i);
  }
  cleanse(secret);
  let zeroed = true;
  for (let i = 0; i < secret.length; i++) {
    if (secret[i] !== 0) {
      zeroed = false;
    }
  }
  expect(zeroed && secret.length === 16, "cleanse zeroes");

  // Native and browser interoperability fixtures.
  const fixtureDsa = decodeHex(dsa_public_key);
  const fixtureDsaSecret = decodeHex(dsa_secret_key);
  const fixtureKem = decodeHex(kem_public_key);
  const fixtureKemSecret = decodeHex(kem_secret_key);
  const fixtureMessage = decodeHex(message);
  const fixtureNativeSig = decodeHex(native_signature);
  const fixtureNativeCiphertext = decodeHex(native_ciphertext);
  const fixtureNativeShared = decodeHex(native_shared_secret);
  const fixtureNobleSig = decodeHex(noble_signature);
  const fixtureNobleCiphertext = decodeHex(noble_ciphertext);
  const fixtureNobleShared = decodeHex(noble_shared_secret);
  expect(
    fixtureDsa !== undefined &&
      fixtureDsaSecret !== undefined &&
      fixtureKem !== undefined &&
      fixtureKemSecret !== undefined &&
      fixtureMessage !== undefined &&
      fixtureNativeSig !== undefined &&
      fixtureNativeCiphertext !== undefined &&
      fixtureNativeShared !== undefined &&
      fixtureNobleSig !== undefined &&
      fixtureNobleCiphertext !== undefined &&
      fixtureNobleShared !== undefined,
    "fixtures decode"
  );
  if (
    fixtureDsa !== undefined &&
    fixtureDsaSecret !== undefined &&
    fixtureKem !== undefined &&
    fixtureKemSecret !== undefined &&
    fixtureMessage !== undefined &&
    fixtureNativeSig !== undefined &&
    fixtureNativeCiphertext !== undefined &&
    fixtureNativeShared !== undefined &&
    fixtureNobleSig !== undefined &&
    fixtureNobleCiphertext !== undefined &&
    fixtureNobleShared !== undefined
  ) {
    expect(
      fixtureDsa.length === 1312 &&
        fixtureDsaSecret.length === 2560 &&
        fixtureKem.length === 1184 &&
        fixtureKemSecret.length === 2400 &&
        fixtureMessage.length === 96,
      "fixture lengths"
    );
    expect(
      mlDsa44Verify(fixtureDsa, fixtureMessage, fixtureNativeSig) === true,
      "native fixture signature verifies"
    );
    expect(
      mlDsa44Sign(fixtureDsaSecret, fixtureMessage) !== undefined,
      "fixture secret key signs"
    );
    expect(
      mlDsa44Verify(fixtureDsa, fixtureMessage, fixtureNobleSig) === true,
      "browser fixture signature verifies natively"
    );
    const encap = mlKem768Encapsulate(fixtureKem);
    const decap =
      encap === undefined
        ? undefined
        : mlKem768Decapsulate(encap.ciphertext, fixtureKemSecret);
    expect(
      encap !== undefined && decap !== undefined && equal(decap, encap.shared_secret),
      "fixture pair round trips natively"
    );
    const nativeShared = mlKem768Decapsulate(fixtureNativeCiphertext, fixtureKemSecret);
    expect(
      nativeShared !== undefined && equal(nativeShared, fixtureNativeShared),
      "native fixture ciphertext decapsulates"
    );
    const nobleShared = mlKem768Decapsulate(fixtureNobleCiphertext, fixtureKemSecret);
    expect(
      nobleShared !== undefined && equal(nobleShared, fixtureNobleShared),
      "browser fixture ciphertext decapsulates natively"
    );
    const altered = mlKem768Decapsulate(flip(fixtureNobleCiphertext), fixtureKemSecret);
    expect(
      altered !== undefined && !equal(altered, fixtureNobleShared),
      "altered browser ciphertext yields a different secret"
    );
  }
  return failures;
}

const count = run();
if (count === 0) {
  print("OQS CHECK: " + checks + " checks passed\n");
} else {
  print("OQS CHECK: " + count + " failures\n");
}
