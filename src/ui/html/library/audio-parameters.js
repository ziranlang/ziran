// The parameters of an AudioWorkletNode by name, see dom_worklet_node.h.
class AudioParamMap {
  constructor() {
    throw new TypeError("Failed to construct 'AudioParamMap': Illegal constructor");
  }
  get size() {
    return own(this, "audio parameters").map.size;
  }
  get(name) {
    return own(this, "audio parameters").map.get(`${name}`);
  }
  has(name) {
    return own(this, "audio parameters").map.has(`${name}`);
  }
  entries() {
    return own(this, "audio parameters").map.entries();
  }
  forEach(action, receiver) {
    const { map } = own(this, "audio parameters");
    if (typeof action !== "function") {
      throw new TypeError(
        "Failed to execute 'forEach' on 'AudioParamMap': parameter 1 is not of type 'Function'."
      );
    }
    map.forEach((value, name) => action.call(receiver, value, name, this));
  }
  keys() {
    return own(this, "audio parameters").map.keys();
  }
  values() {
    return own(this, "audio parameters").map.values();
  }
}
Object.defineProperty(AudioParamMap.prototype, Symbol.iterator, {
  value: AudioParamMap.prototype.entries,
  configurable: true,
  writable: true
});

return web({
  _paramMap: (names, values) =>
    make(AudioParamMap, {
      kind: "audio parameters",
      map: new Map(names.map((name, i) => [name, values[i]]))
    }),
  AudioParamMap
});
