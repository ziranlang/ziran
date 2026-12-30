import { print } from "ziran";

export function main() {
  const frame = window.document.createElement("iframe");
  window.document.body.appendChild(frame);
  try {
    const child = frame.contentWindow as any;
    const receiver = new window.EventTarget();
    const proto = child.GPUDevice.prototype;
    const event = new child.GPUUncapturedErrorEvent("uncapturederror", {
      error: new child.GPUValidationError("invalid binding")
    });
    let count = 0;
    const listener = (e: any) => {
      if (e === event && e.currentTarget === receiver) {
        count++;
      }
    };
    Reflect.apply(proto.addEventListener, receiver, [event.type, listener, true]);
    receiver.dispatchEvent(event);
    Reflect.apply(proto.removeEventListener, receiver, [event.type, listener, true]);
    receiver.dispatchEvent(event);
    if (count !== 1) {
      throw Error("Borrowed listener did not use receiver");
    }
    for (const method of [
      proto.addEventListener,
      proto.removeEventListener,
      child.EventTarget.prototype.dispatchEvent
    ]) {
      let correct = false;
      try {
        Reflect.apply(method, proto, [event.type, listener]);
      } catch (e) {
        correct = e instanceof child.TypeError && !(e instanceof TypeError);
      }
      if (!correct) {
        throw Error("Wrong EventTarget error realm");
      }
    }
    print("Cross-realm EventTarget passed");
  } finally {
    frame.remove();
  }
}
