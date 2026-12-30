// The Payment Request standard. A request checks its data, but an app has no payment
// method to show.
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

// ---- The data of a request

function amountOf(value, total, where) {
  const { currency, value: number } = dictionary(required(value, "amount"), "amount");
  const code = String(required(currency, "currency"));
  const text = String(required(number, "value"));
  if (!/^[a-z]{3}$/i.test(code)) {
    throw new RangeError(
      `'${code}' is not a valid ISO 4217 currency code, should be well-formed 3-letter alphabetic code.`
    );
  }
  if (!/^-?\d+(\.\d+)?$/.test(text)) {
    refuse(`'${text}' is not a valid amount format for ${where}`);
  }
  if (total && text.startsWith("-")) {
    refuse("Total amount value should be non-negative");
  }
  return { currency: code.toUpperCase(), value: text };
}

function item(value, total = false, where = total ? "total" : "display items") {
  const { amount, label, pending = false } = dictionary(value, where);
  return {
    amount: amountOf(amount, total, where),
    label: String(required(label, "label")),
    pending: Boolean(pending)
  };
}

function shipping(value) {
  const { amount, id, label, selected = false } = dictionary(value, "shipping option");
  return {
    amount: amountOf(amount, false, "shipping options"),
    id: String(required(id, "id")),
    label: String(required(label, "label")),
    selected: Boolean(selected)
  };
}

function method(value) {
  const name = String(required(value, "supportedMethods"));
  let valid = /^[a-z]+(-[a-z][a-z\d]*)*$/.test(name);
  if (name.includes(":")) {
    try {
      const { protocol, username, password } = new URL(name);
      valid = protocol === "https:" && !username && !password;
    } catch {
      valid = false;
    }
  }
  if (!valid) {
    throw new RangeError("Invalid payment method identifier format");
  }
  return name;
}

function serializable(data) {
  if (data !== undefined && JSON.stringify(data) === undefined) {
    refuse("The data is not an object.");
  }
}

function modifier(value) {
  const {
    additionalDisplayItems = [],
    data,
    supportedMethods,
    total
  } = dictionary(value, "modifier");
  serializable(data);
  method(supportedMethods);
  if (total !== undefined) {
    item(total, true, "modifier total");
  }
  Array.from(additionalDisplayItems, (entry) =>
    item(entry, false, "additional display items")
  );
}

/** Checks DETAILS of a request or, without FIRST, of an update. */
function detailsOf(value, first, wantsShipping) {
  const { displayItems = [], modifiers = [], shippingOptions = [] } = value;
  const total = first ? required(value.total, "total") : value.total;
  if (total !== undefined) {
    item(total, true);
  }
  Array.from(displayItems, (entry) => item(entry));
  const ways = Array.from(shippingOptions, shipping);
  if (wantsShipping && new Set(ways.map(({ id }) => id)).size !== ways.length) {
    refuse("Cannot have duplicate shipping option identifiers");
  }
  Array.from(modifiers, modifier);
  return wantsShipping ? (ways.findLast(({ selected }) => selected)?.id ?? null) : null;
}

const ERRORS = [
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
];

function update(value, wantsShipping) {
  const given = dictionary(value, "details");
  const { error, paymentMethodErrors, shippingAddressErrors } = given;
  if (error !== undefined) {
    String(error);
  }
  serializable(paymentMethodErrors);
  const errors = dictionary(shippingAddressErrors, "shippingAddressErrors");
  for (const name of ERRORS) {
    const problem = errors[name];
    if (problem !== undefined) {
      String(problem);
    }
  }
  return detailsOf(given, false, wantsShipping);
}

// ---- The classes

class PaymentRequest extends EventTarget {
  constructor(methods, details, options) {
    if (!arguments.length) {
      refuse("1 argument required, but only 0 present.");
    }
    const names = Array.from(methods, (value) => {
      const { data, supportedMethods } = dictionary(value, "method");
      serializable(data);
      return method(supportedMethods);
    });
    if (!names.length) {
      refuse("At least one payment method is required");
    }
    if (new Set(names).size !== names.length) {
      throw new RangeError("Cannot have duplicate payment method identifiers");
    }
    const given = dictionary(required(details, "details"), "parameter 2");
    const {
      requestPayerEmail = false,
      requestPayerName = false,
      requestPayerPhone = false,
      requestShipping = false,
      shippingType = "shipping"
    } = dictionary(options, "parameter 3");
    void [requestPayerEmail, requestPayerName, requestPayerPhone];
    if (!["shipping", "delivery", "pickup"].includes(String(shippingType))) {
      refuse(
        `The provided value '${shippingType}' is not a valid enum value of type PaymentShippingType.`
      );
    }
    const { id = crypto.randomUUID() } = given;
    const wantsShipping = Boolean(requestShipping);
    const shippingOption = detailsOf(given, true, wantsShipping);
    if (!host("policy", "payment")) {
      wrong(
        "SecurityError",
        'Must be in a top-level browsing context or an iframe needs to specify allow="payment" explicitly'
      );
    }
    super();
    states.set(this, {
      kind: "payment request",
      id: String(id),
      shippingAddress: null,
      shippingOption,
      shippingType: wantsShipping ? String(shippingType) : null,
      wantsShipping,
      shown: false
    });
  }
  show(changes) {
    return attempt(async () => {
      const state = own(this, "payment request");
      if (state.shown) {
        wrong("InvalidStateError", "Already called show() once");
      }
      state.shown = true;
      if (changes !== undefined) {
        state.shippingOption =
          update(await changes, state.wantsShipping) ?? state.shippingOption;
      }
      wrong("NotSupportedError", "The app has none of the payment methods.");
    });
  }
  abort() {
    return attempt(() => {
      own(this, "payment request");
      wrong(
        "InvalidStateError",
        "No show() or retry() in progress, so nothing to abort"
      );
    });
  }
  canMakePayment() {
    return attempt(() => own(this, "payment request") && false);
  }
  hasEnrolledInstrument() {
    return attempt(() => own(this, "payment request") && false);
  }
}
readable(
  PaymentRequest,
  "payment request",
  "id",
  "shippingAddress",
  "shippingOption",
  "shippingType"
);
handlers(
  PaymentRequest,
  "paymentmethodchange",
  "shippingaddresschange",
  "shippingoptionchange"
);

class PaymentResponse extends Hidden {
  complete() {
    return attempt(() => own(this, "payment response"));
  }
  retry() {
    return attempt(() => own(this, "payment response"));
  }
  toJSON() {
    return own(this, "payment response");
  }
}
readable(
  PaymentResponse,
  "payment response",
  "requestId",
  "methodName",
  "details",
  "shippingAddress",
  "shippingOption",
  "payerName",
  "payerEmail",
  "payerPhone"
);
handlers(PaymentResponse, "payerdetailchange");

class PaymentAddress {
  constructor() {
    refuse("Illegal constructor");
  }
  toJSON() {
    const state = own(this, "payment address");
    return Object.fromEntries(ERRORS.map((name) => [name, state[name]]));
  }
}
readable(PaymentAddress, "payment address", ...ERRORS);

class PaymentRequestUpdateEvent extends Event {
  updateWith(details) {
    void details;
    if (!this.isTrusted) {
      wrong("InvalidStateError", "Cannot update details when the event is not trusted");
    }
  }
}

const parts = new WeakMap();

class PaymentMethodChangeEvent extends PaymentRequestUpdateEvent {
  constructor(type, init) {
    const { methodDetails = null, methodName = "" } = dictionary(init, "parameter 2");
    super(type, init);
    parts.set(this, { methodDetails, methodName: String(methodName) });
  }
  get methodDetails() {
    return parts.get(this).methodDetails;
  }
  get methodName() {
    return parts.get(this).methodName;
  }
}

return web({
  PaymentAddress,
  PaymentMethodChangeEvent,
  PaymentRequest,
  PaymentRequestUpdateEvent,
  PaymentResponse
});
