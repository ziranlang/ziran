// The Credential Management and Web Authentication standards. An app has no authenticator
// and no password manager: what would need one is refused, as after a user who said no.
const refuse = (message) => {
  throw new TypeError(message);
};
const wrong = (name, message) => {
  throw new DOMException(message, name);
};
const required = (value, name) =>
  value === undefined
    ? refuse(`Failed to read the '${name}' property: Required member is undefined.`)
    : value;

// ---- Options as JSON

/** Whether the options are of a call, with buffers, or of JSON, with text for them. */
let binary = false;

function bytesOf(value, name) {
  if (binary) {
    return ArrayBuffer.isView(value) || value instanceof ArrayBuffer
      ? value
      : refuse(`The '${name}' is not an ArrayBuffer or a view of one.`);
  }
  const text = String(required(value, name));
  if (!/^[\w-]*$/.test(text) || text.length % 4 === 1) {
    wrong("EncodingError", `'${name}' contains invalid base64url data`);
  }
  const plain = atob(text.replace(/-/g, "+").replace(/_/g, "/"));
  return Uint8Array.from(plain, (c) => c.charCodeAt(0)).buffer;
}

/** The members of SOURCE that are there, each converted by its function in RULES. */
function convert(source, rules, name = "options") {
  const from = dictionary(source, name);
  const result = {};
  for (const [key, rule] of Object.entries(rules)) {
    const value = from[key];
    const [change, fallback] = Array.isArray(rule) ? rule : [rule];
    if (value !== undefined) {
      result[key] = change(value, key);
    } else if (fallback === required) {
      required(value, key);
    } else if (fallback !== undefined) {
      result[key] = structuredClone(fallback);
    }
  }
  return result;
}

const nested = (rules) => (value, name) => convert(value, rules, name);
const list = (change) => (value, name) =>
  Array.from(value, (item) => change(item, name));
const values = nested({ first: [bytesOf, required], second: bytesOf });
const descriptor = nested({
  id: [bytesOf, required],
  transports: list(String),
  type: [String, required]
});
const extensions = nested({
  appid: String,
  appidExclude: String,
  credBlob: bytesOf,
  credentialProtectionPolicy: String,
  credProps: Boolean,
  enforceCredentialProtectionPolicy: Boolean,
  getCredBlob: Boolean,
  hmacCreateSecret: Boolean,
  largeBlob: nested({ read: Boolean, support: String, write: bytesOf }),
  minPinLength: Boolean,
  prf: nested({
    eval: values,
    evalByCredential: (record) =>
      Object.fromEntries(
        Object.entries(record).map(([key, value]) => [key, values(value)])
      )
  })
});
const creation = nested({
  attestation: [String, "none"],
  authenticatorSelection: nested({
    authenticatorAttachment: String,
    requireResidentKey: [Boolean, false],
    residentKey: String,
    userVerification: String
  }),
  challenge: [bytesOf, required],
  excludeCredentials: [list(descriptor), []],
  extensions,
  hints: [list(String), []],
  pubKeyCredParams: [
    list(nested({ alg: [Number, required], type: [String, required] })),
    required
  ],
  rp: [nested({ id: String, name: [String, required] }), required],
  timeout: Number,
  user: [
    nested({
      displayName: [String, required],
      id: [bytesOf, required],
      name: [String, required]
    }),
    required
  ]
});
const request = nested({
  allowCredentials: [list(descriptor), []],
  challenge: [bytesOf, required],
  extensions,
  hints: [list(String), []],
  rpId: String,
  timeout: Number,
  userVerification: [String, "preferred"]
});

// ---- Credentials

class Credential {
  constructor() {
    refuse("Illegal constructor");
  }
  static isConditionalMediationAvailable() {
    return Promise.resolve(false);
  }
}
readable(Credential, "credential", "id", "type");

/** A credential of CLASS with STATE. */
function credential(Class, state) {
  const object = Object.create(Class.prototype);
  states.set(object, { kind: "credential", ...state });
  return object;
}

const link = (value) => {
  if (value === undefined || value === "") {
    return "";
  }
  try {
    return new URL(String(value), document.baseURI).href;
  } catch {
    return wrong("SyntaxError", `'${value}' is not a valid URL.`);
  }
};
const filled = (value, name) =>
  String(required(value, name)) || refuse(`'${name}' must not be empty.`);

/** What PasswordCredential takes from a form: the fields that say what they are for. */
function formData(form) {
  const found = {};
  for (const field of form.elements) {
    const use = String(field.autocomplete ?? "").split(" ");
    if (field.name && use.includes("username")) {
      found.id = field.value;
    } else if (
      field.name &&
      (use.includes("current-password") || use.includes("new-password"))
    ) {
      found.password = field.value;
    } else if (field.name && use.includes("name")) {
      found.name = field.value;
    } else if (field.name && use.includes("photo")) {
      found.iconURL = field.value;
    }
  }
  return found;
}

class PasswordCredential extends Credential {
  constructor(data) {
    const given =
      data instanceof HTMLFormElement
        ? formData(data)
        : dictionary(data, "parameter 1");
    const { iconURL, id, name = "", password } = given;
    return Object.setPrototypeOf(
      credential(PasswordCredential, {
        type: "password",
        id: filled(id, "id"),
        password: filled(password, "password"),
        name: String(name),
        iconURL: link(iconURL)
      }),
      new.target.prototype
    );
  }
}
readable(PasswordCredential, "credential", "password", "name", "iconURL");

class FederatedCredential extends Credential {
  constructor(data) {
    const {
      iconURL,
      id,
      name = "",
      protocol = null,
      provider
    } = dictionary(data, "parameter 1");
    return Object.setPrototypeOf(
      credential(FederatedCredential, {
        type: "federated",
        id: filled(id, "id"),
        provider: new URL(link(filled(provider, "provider"))).origin,
        protocol,
        name: String(name),
        iconURL: link(iconURL)
      }),
      new.target.prototype
    );
  }
}
readable(FederatedCredential, "credential", "provider", "protocol", "name", "iconURL");

const CAPABILITIES = [
  "conditionalCreate",
  "conditionalGet",
  "extension:appid",
  "extension:credProps",
  "extension:largeBlob",
  "extension:prf",
  "hybridTransport",
  "passkeyPlatformAuthenticator",
  "relatedOrigins",
  "signalAllAcceptedCredentials",
  "signalCurrentUserDetails",
  "signalUnknownCredential",
  "userVerifyingPlatformAuthenticator"
];

/** Nothing keeps credentials that could hear a signal, but its options have to be valid. */
const signal = (options, ...names) =>
  attempt(() => {
    const given = dictionary(options, "parameter 1");
    const found = names.map((name) => required(given[name], name));
    found.forEach((value, i) => {
      if (/credentialIds?$/i.test(names[i]) || names[i] === "userId") {
        [value].flat().forEach((id) => {
          try {
            bytesOf(id, names[i]);
          } catch {
            refuse(`Invalid base64url string for ${names[i]}.`);
          }
        });
      }
    });
  });

class PublicKeyCredential extends Credential {
  getClientExtensionResults() {
    return own(this, "public key").extensions;
  }
  toJSON() {
    return own(this, "public key").json;
  }
  static getClientCapabilities() {
    return Promise.resolve(
      Object.fromEntries(CAPABILITIES.map((name) => [name, false]))
    );
  }
  static isConditionalMediationAvailable() {
    return Promise.resolve(false);
  }
  static isUserVerifyingPlatformAuthenticatorAvailable() {
    return Promise.resolve(false);
  }
  static parseCreationOptionsFromJSON(options) {
    return creation(options);
  }
  static parseRequestOptionsFromJSON(options) {
    return request(options);
  }
  static signalAllAcceptedCredentials(options) {
    return signal(options, "allAcceptedCredentialIds", "rpId", "userId");
  }
  static signalCurrentUserDetails(options) {
    return signal(options, "displayName", "name", "rpId", "userId");
  }
  static signalUnknownCredential(options) {
    return signal(options, "credentialId", "rpId");
  }
}
readable(
  PublicKeyCredential,
  "public key",
  "rawId",
  "response",
  "authenticatorAttachment"
);

class DigitalCredential extends Credential {
  toJSON() {
    return own(this, "digital").json;
  }
  static userAgentAllowsProtocol(protocol) {
    return /^[a-z\d-]+$/.test(String(protocol));
  }
}
readable(DigitalCredential, "digital", "protocol", "data");

class AuthenticatorResponse {
  constructor() {
    refuse("Illegal constructor");
  }
}
readable(AuthenticatorResponse, "authenticator", "clientDataJSON");

class AuthenticatorAssertionResponse extends AuthenticatorResponse {}
readable(
  AuthenticatorAssertionResponse,
  "assertion",
  "authenticatorData",
  "signature",
  "userHandle"
);

class AuthenticatorAttestationResponse extends AuthenticatorResponse {
  getAuthenticatorData() {
    return own(this, "attestation").data;
  }
  getPublicKey() {
    return own(this, "attestation").key;
  }
  getPublicKeyAlgorithm() {
    return own(this, "attestation").algorithm;
  }
  getTransports() {
    return own(this, "attestation").transports;
  }
}
readable(AuthenticatorAttestationResponse, "attestation", "attestationObject");

// ---- navigator.credentials

const MEDIATION = ["conditional", "immediate", "optional", "required", "silent"];

const refused = () =>
  wrong("NotAllowedError", "The operation either timed out or was not allowed.");

function begin(container, options) {
  own(container, "credentials");
  const given = dictionary(options, "parameter 1");
  const { mediation = "optional", publicKey } = given;
  if (!MEDIATION.includes(String(mediation))) {
    refuse(
      `The provided value '${mediation}' is not a valid enum value of type CredentialMediationRequirement.`
    );
  }
  const { signal: stop } = given;
  if (stop !== undefined && !(stop instanceof AbortSignal)) {
    refuse("The signal is not an AbortSignal.");
  }
  return { given, publicKey, stop };
}

/** Reads VALUE, the public key options of a call, as RULES say. */
function read(rules, value) {
  binary = true;
  try {
    return rules(value, "publicKey");
  } finally {
    binary = false;
  }
}

const halt = (signal) => {
  if (signal?.aborted) {
    throw signal.reason;
  }
};

class CredentialsContainer {
  constructor() {
    refuse("Illegal constructor");
  }
  create(options) {
    return attempt(() => {
      const { given, publicKey, stop } = begin(this, options);
      const { federated, password } = given;
      if (publicKey !== undefined) {
        read(creation, publicKey);
      }
      halt(stop);
      if (
        [federated, password, publicKey].filter((value) => value !== undefined)
          .length !== 1
      ) {
        wrong(
          "NotSupportedError",
          "Only exactly one of 'password', 'federated', and 'publicKey' credential types are currently supported."
        );
      }
      if (publicKey !== undefined) {
        refused();
      }
      return password === undefined
        ? new FederatedCredential(federated)
        : new PasswordCredential(password);
    });
  }
  get(options) {
    return attempt(() => {
      const { given, publicKey, stop } = begin(this, options);
      if (publicKey !== undefined) {
        read(request, publicKey);
      }
      halt(stop);
      if (publicKey !== undefined) {
        refused();
      }
      if (!given.password && given.federated === undefined) {
        wrong("NotSupportedError", "No credential type was specified in the request.");
      }
      return null;
    });
  }
  store(value) {
    return attempt(() => {
      own(this, "credentials");
      if (!(value instanceof Credential)) {
        refuse("parameter 1 is not of type 'Credential'.");
      }
      wrong("NotSupportedError", "The app has no store for credentials.");
    });
  }
  preventSilentAccess() {
    return attempt(() => {
      own(this, "credentials");
    });
  }
}

return web({
  _credentials: make(CredentialsContainer, { kind: "credentials" }),
  AuthenticatorAssertionResponse,
  AuthenticatorAttestationResponse,
  AuthenticatorResponse,
  Credential,
  CredentialsContainer,
  DigitalCredential,
  FederatedCredential,
  PasswordCredential,
  PublicKeyCredential
});
