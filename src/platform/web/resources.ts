// Well-known keys are shared across realms, outside the global symbol registry.
// Older Node hosts expose registered Node-specific disposal keys instead.
function wellKnown(key: "dispose" | "asyncDispose") {
  const symbol = Symbol[key];
  return typeof symbol === "symbol" && Symbol.keyFor(symbol) === undefined
    ? symbol
    : Symbol(`Symbol.${key}`);
}

export const disposeKey = wellKnown("dispose");
export const asyncDisposeKey = wellKnown("asyncDispose");

type Constructors = { SuppressedError: any };
const realms = new WeakMap<Function, Constructors>();

function field(value: unknown) {
  return { value, writable: true, configurable: true };
}

// A foreign newTarget with a primitive prototype selects its own realm's
// intrinsic. Read the prototype once, including for a proxied newTarget.
function prototypeOf(target: Function, home: Constructors) {
  const proto = target.prototype;
  if (Object(proto) === proto) {
    return proto;
  }
  const realm = realms.get(Object.getPrototypeOf(target)) ?? home;
  return realm.SuppressedError.prototype;
}

export function resourceIntrinsics(
  functionPrototype: Function,
  ErrorCtor: ErrorConstructor,
  errorPrototype: object
) {
  const home = {} as Constructors;
  realms.set(functionPrototype, home);
  const suppressedPrototype = Object.create(errorPrototype, {
    name: field("SuppressedError"),
    message: field("")
  });
  const makeError = (args: any[], target: Function) => {
    const proto = prototypeOf(target, home);
    const error = Object.setPrototypeOf(new ErrorCtor(args[2]), proto);
    return Object.defineProperties(error, {
      error: field(args[0]),
      suppressed: field(args[1])
    });
  };
  const SuppressedError = new Proxy(
    function SuppressedError(_error, _suppressed, _message) {},
    {
      apply(_target, _this, args) {
        return makeError(args, SuppressedError);
      },
      construct(_target, args, newTarget) {
        return makeError(args, newTarget);
      }
    }
  );
  home.SuppressedError = SuppressedError;
  Object.setPrototypeOf(SuppressedError, ErrorCtor);
  Object.defineProperties(SuppressedError, {
    name: { value: "SuppressedError", configurable: true },
    prototype: { value: suppressedPrototype, writable: false }
  });
  Object.defineProperty(suppressedPrototype, "constructor", field(SuppressedError));
  return home;
}

export function installRealmResources(realm: any) {
  const intrinsics = resourceIntrinsics(
    realm.Function.prototype,
    realm.Error,
    realm.Error.prototype
  );
  for (const name of Object.keys(intrinsics)) {
    Object.defineProperty(realm, name, field(intrinsics[name]));
  }
  for (const [key, symbol] of [
    ["dispose", disposeKey],
    ["asyncDispose", asyncDisposeKey]
  ] as const) {
    if (!Object.hasOwn(realm.Symbol, key)) {
      Object.defineProperty(realm.Symbol, key, { value: symbol });
    }
  }
  return realm;
}
