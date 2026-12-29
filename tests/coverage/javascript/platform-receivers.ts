import type { secureBrowser } from "./secure-browser.ts";

// Check cross-realm receiver validation without creating a subscription, reading
// a location, driving haptics, speaking or opening a transport connection.
export function platformReceivers({ run }: ReturnType<typeof secureBrowser>) {
  function check(
    owner: string,
    setup: string,
    fields: string[],
    methods: Record<string, string> = {}
  ) {
    const start = `const frame=window.document.createElement('iframe');window.document.body.appendChild(frame);try{const child=frame.contentWindow as Window & typeof globalThis;${setup}const proto=child.${owner}.prototype;`;
    const end = `let returned=false;try{const result=Reflect.apply(operation,receiver,args);returned=true;await result;print('accepted');}catch(e){print(returned,e instanceof child.TypeError,e instanceof window.TypeError,(e as Error).name);}}finally{frame.remove();}`;
    for (const field of fields) {
      run(
        owner + "." + field,
        start +
          `const operation=Object.getOwnPropertyDescriptor(proto,'${field}')!.get!;const args:unknown[]=[];` +
          end
      );
    }
    for (const [key, args] of Object.entries(methods)) {
      run(
        owner + "." + key,
        start + `const operation=proto.${key};const args:unknown[]=[${args}];` + end
      );
    }
  }
  const gamepad = `const receiver=window.navigator;const pads=child.Navigator.prototype.getGamepads.call(receiver);print(Array.isArray(pads));`;
  check("Gamepad", gamepad, [
    "id",
    "index",
    "connected",
    "timestamp",
    "mapping",
    "axes",
    "buttons",
    "vibrationActuator"
  ]);
  check("GamepadButton", gamepad, ["pressed", "touched", "value"]);
  check("GamepadHapticActuator", gamepad, [], {
    playEffect: "'dual-rumble',{duration:0}",
    reset: ""
  });
  const location = `const receiver=window.navigator.geolocation;child.Geolocation.prototype.clearWatch.call(receiver,0);print(receiver===window.navigator.geolocation);`;
  check("GeolocationPosition", location, ["coords", "timestamp"], { toJSON: "" });
  check(
    "GeolocationCoordinates",
    location,
    [
      "latitude",
      "longitude",
      "altitude",
      "accuracy",
      "altitudeAccuracy",
      "heading",
      "speed"
    ],
    { toJSON: "" }
  );
  const push = `const receiver=window.navigator.serviceWorker;print(Reflect.get(child.ServiceWorkerContainer.prototype,'controller',receiver)===receiver.controller);`;
  check("PushSubscription", push, ["endpoint", "expirationTime", "options"], {
    getKey: "'p256dh'",
    toJSON: "",
    unsubscribe: ""
  });
  check("PushSubscriptionOptions", push, ["userVisibleOnly", "applicationServerKey"]);
  check(
    "SpeechSynthesisVoice",
    `const receiver=new window.SpeechSynthesisUtterance('hello');print(Reflect.get(child.SpeechSynthesisUtterance.prototype,'text',receiver));`,
    ["voiceURI", "name", "lang", "localService", "default"]
  );
  check(
    "WebTransportBidirectionalStream",
    `const receiver=new window.TransformStream();print(Reflect.get(child.TransformStream.prototype,'readable',receiver)===receiver.readable,Reflect.get(child.TransformStream.prototype,'writable',receiver)===receiver.writable);`,
    ["readable", "writable"]
  );
}
