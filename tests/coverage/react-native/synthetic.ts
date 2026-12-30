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
    typeof event.timeStamp,
    event.isTrusted,
    event.dispatchConfig,
    typeof payload,
    event.target?.id,
    event.currentTarget?.id,
    event.currentTarget?.nodeName
  ];
}

export const eventTargets = (type: string) =>
  ["target", "currentTarget"].map((key) => `${type}.${key}`);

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
    "timeStamp",
    "isTrusted",
    "dispatchConfig",
    "nativeEvent",
    "preventDefault",
    "stopPropagation"
  ]
    .map((key) => type + "." + key)
    .concat(eventTargets(type));
}
