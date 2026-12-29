// Record each transition inside the listener, while Fabric owns the event.
export function exerciseEvent(event: any) {
  const status = () => [
    event.defaultPrevented,
    event.isDefaultPrevented(),
    event.isPropagationStopped()
  ];
  const before = status();
  const payload = event.nativeEvent;
  event.persist();
  const kept = status();
  event.preventDefault();
  const prevented = status();
  event.stopPropagation();
  return [
    before,
    kept,
    prevented,
    status(),
    event.nativeEvent === payload,
    event.type,
    event.cancelable,
    event.bubbles,
    event.eventPhase,
    event.isTrusted,
    event.dispatchConfig
  ];
}

export function eventMethods(type: string) {
  return [
    "defaultPrevented",
    "isDefaultPrevented",
    "isPropagationStopped",
    "persist",
    "type",
    "cancelable",
    "bubbles",
    "eventPhase",
    "isTrusted",
    "dispatchConfig",
    "preventDefault",
    "stopPropagation"
  ].map((key) => type + "." + key);
}
