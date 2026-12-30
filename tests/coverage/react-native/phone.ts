import { fails, wait, type Case } from "./case.ts";

/* What React Native asks of the phone's own modules: a host replaces one of their
 * methods and keeps what it is called with. */
export type Ask = (
  module: string,
  method: string,
  answer?: any
) => { calls: any[][]; end: () => void };

/** Replaces methods of these modules. */
export const askOf =
  (modules: any): Ask =>
  (module, method, answer) => {
    const own = (modules[module] ??= {}),
      before = own[method],
      calls: any[][] = [];
    own[method] = (...args: any[]) => {
      calls.push(args);
      return answer?.(...args);
    };
    return {
      calls,
      end: () => {
        own[method] = before;
      }
    };
  };

export function phoneCases(R: any, ask: Ask, create: any, mount: any): Case[] {
  const all = (owner: string, names: string) =>
    names.split(" ").map((name) => `${owner}.${name}`);
  const told = async (
    module: string,
    method: string,
    answer: any,
    run: () => any
  ): Promise<any[]> => {
    const { calls, end } = ask(module, method, answer);
    try {
      const result = await run();
      return [calls, result ?? null];
    } finally {
      end();
    }
  };
  const later = (value: any) => () => Promise.resolve(value);
  return [
    {
      id: "Share.share hands a text to the phone",
      covers: [
        "Share.share",
        ...all("ShareAction", "action activityType"),
        ...all("ShareContent", "message title"),
        "ShareOptions.dialogTitle"
      ],
      run: async () => {
        const answer = later({ action: "sharedAction" });
        const share = (...args: any[]) =>
          told("ShareModule", "share", answer, () => R.Share.share(...args));
        return [
          await share({ message: "Words", title: "Title" }, { dialogTitle: "Send" }),
          await share({ message: "Only words" }),
          await share({ message: "", url: "a://b" }, {}),
          fails(() => R.Share.share({ title: "no words" })),
          fails(() => R.Share.share({ message: "a", title: 3 })),
          fails(() => R.Share.share("text")),
          fails(() => R.Share.share({ message: "a" }, null))
        ];
      }
    },
    {
      id: "Linking opens the settings and other applications",
      covers: all("Linking", "openSettings sendIntent"),
      run: async () => [
        await told("IntentAndroid", "openSettings", later(null), () =>
          R.Linking.openSettings()
        ),
        await told("IntentAndroid", "sendIntent", later(null), () =>
          R.Linking.sendIntent("android.settings.SETTINGS", [
            { key: "a", value: 1 },
            { key: "b", value: true }
          ])
        )
      ]
    },
    {
      id: "BackHandler.exitApp leaves the application",
      covers: ["BackHandler.exitApp"],
      run: () =>
        told(
          "DeviceEventManager",
          "invokeDefaultBackPressHandler",
          () => {},
          () => R.BackHandler.exitApp()
        )
    },
    {
      id: "AccessibilityInfo announces a text",
      covers: all(
        "AccessibilityInfo",
        "announceForAccessibility announceForAccessibilityWithOptions"
      ),
      run: () =>
        told(
          "AccessibilityInfo",
          "announceForAccessibility",
          () => {},
          () => {
            R.AccessibilityInfo.announceForAccessibility("first");
            R.AccessibilityInfo.announceForAccessibilityWithOptions("second", {
              queue: true
            });
          }
        )
    },
    {
      id: "AccessibilityInfo and UIManager send an event of a view",
      covers: ["AccessibilityInfo", "UIManager"].map(
        (name) => `${name}.sendAccessibilityEvent`
      ),
      run: async () => {
        const ref: any = { current: null };
        const page = await mount(() => create(R.View, { ref, nativeID: "own" }));
        const seen = await told(
          "AccessibilityInfo",
          "sendAccessibilityEvent",
          () => {},
          () => {
            for (const name of [
              "click",
              "focus",
              "viewHoverEnter",
              "windowStateChange"
            ]) {
              R.AccessibilityInfo.sendAccessibilityEvent(ref.current, name);
            }
            for (const code of [1, 8, 32, 128, 2]) {
              const tag = R.findNodeHandle(ref.current);
              R.UIManager.sendAccessibilityEvent(tag, code);
            }
          }
        );
        page.close();
        return seen;
      }
    },
    {
      id: "usePressability makes a sound and keeps a finger nearby",
      covers: ["android_disableSound", "hitSlop", "pressRectOffset"].map(
        (name) => `PressabilityConfig.${name}`
      ),
      run: async () => {
        const measure = (done: any) => done(0, 0, 50, 50, 100, 100);
        const touch = (pageX: number, timestamp: number): any => ({
          persist: () => true,
          stopPropagation: () => true,
          currentTarget: { measure },
          nativeEvent: { pageX, pageY: 120, touches: [], changedTouches: [], timestamp }
        });
        const seen: any[] = [];
        for (const config of [
          {},
          { android_disableSound: true },
          { hitSlop: 15 },
          { pressRectOffset: { right: 5 } },
          { hitSlop: { right: 4 }, pressRectOffset: 40 }
        ]) {
          let handlers: any;
          const Own = () => {
            handlers = R.usePressability({
              minPressDuration: 0,
              onPress: () => {},
              ...config
            });
            return null;
          };
          const page = await mount(() => create(Own, {}));
          const row: any[] = [];
          // The view ends at 150. Where does a finger stop to press it?
          for (const x of [120, 152, 158, 168, 182, 192, 200]) {
            const [calls] = await told(
              "SoundManager",
              "playTouchSound",
              () => {},
              async () => {
                handlers.onResponderGrant(touch(120, 1));
                await wait(10);
                handlers.onResponderMove(touch(x, 2));
                handlers.onResponderRelease(touch(x, 3));
                await wait(10);
              }
            );
            row.push(calls.length);
          }
          page.close();
          seen.push(row);
        }
        return seen;
      }
    },
    {
      id: "PermissionsAndroid explains why it asks",
      covers: ["title", "message", "buttonPositive", "buttonNegative", "buttonNeutral"]
        .map((name) => `Rationale.${name}`)
        .concat("PermissionsAndroid.request", "PermissionsAndroid.requestPermission"),
      run: async () => {
        const P = R.PermissionsAndroid,
          { CAMERA } = P.PERMISSIONS;
        const why = {
          title: "Camera",
          message: "To take a picture",
          buttonPositive: "Fine",
          buttonNegative: "No",
          buttonNeutral: "Later"
        };
        const seen: any[] = [];
        for (const shows of [true, false]) {
          for (const act of ["read", "fail"]) {
            for (const method of ["request", "requestPermission"]) {
              const rows = ask(
                "PermissionsAndroid",
                "shouldShowRequestPermissionRationale",
                later(shows)
              );
              const asked = ask(
                "PermissionsAndroid",
                "requestPermission",
                later("granted")
              );
              const dialogs = ask(
                "DialogManagerAndroid",
                "showAlert",
                (_: any, failed: any, done: any) =>
                  act === "read" ? done("buttonClicked", -2) : failed("no window")
              );
              try {
                const answer = await P[method](CAMERA, why).catch(
                  (error: any) => error.message
                );
                seen.push([
                  answer,
                  rows.calls,
                  asked.calls,
                  dialogs.calls.map(([options]) => options)
                ]);
              } finally {
                dialogs.end();
                asked.end();
                rows.end();
              }
            }
          }
        }
        return seen;
      }
    },
    {
      id: "The developer menu gets items and a reload",
      covers: [
        ...all("DevSettings", "addMenuItem onFastRefresh reload"),
        "DevMenu.show"
      ],
      run: async () => {
        const pressed: string[] = [];
        const add = (name: string) =>
          told(
            "DevSettings",
            "addMenuItem",
            () => {},
            () => R.DevSettings.addMenuItem("Own item", () => pressed.push(name))
          );
        const reload = (...reason: any[]) =>
          told(
            "DevSettings",
            "reloadWithReason",
            () => {},
            () => R.DevSettings.reload(...reason)
          );
        const press = (title: string) =>
          R.DeviceEventEmitter.emit("didPressMenuItem", { title });
        const seen: any[] = [await add("first")];
        press("Own item");
        press("Other item");
        seen.push(await add("second"));
        press("Own item");
        return [
          ...seen,
          pressed,
          await reload("changed"),
          await reload(),
          await told(
            "DevSettings",
            "onFastRefresh",
            () => {},
            () => R.DevSettings.onFastRefresh()
          ),
          await told(
            "DevMenu",
            "show",
            () => {},
            () => R.DevMenu.show()
          )
        ];
      }
    },
    {
      id: "Networking hands requests to the phone",
      covers: all("Networking", "abortRequest addListener clearCookies sendRequest"),
      run: async () => {
        const N = R.Networking,
          ids: number[] = [],
          got: any[] = [];
        const send = (body: any, headers = {}) =>
          told(
            "Networking",
            "sendRequest",
            () => {},
            () =>
              N.sendRequest(
                "POST",
                "tracked",
                "http://localhost/a",
                headers,
                body,
                "text",
                false,
                500,
                (id: number) => ids.push(id),
                true
              )
          );
        const listener = N.addListener("didReceiveNetworkData", (event: any) =>
          got.push(event)
        );
        const bytes = new Uint8Array([1, 2, 250]);
        const seen = [
          await send("words", { "X-Own": "1", Accept: "text/plain" }),
          await send({ uri: "file:///a" }),
          await send(bytes)
        ];
        // The first number depends on what ran before.
        const first = ids[0];
        for (const [[args]] of seen) {
          args[2] -= first;
        }
        R.DeviceEventEmitter.emit("didReceiveNetworkData", [1, "abc"]);
        listener.remove();
        R.DeviceEventEmitter.emit("didReceiveNetworkData", [1, "def"]);
        return [
          ...seen,
          ids.map((id) => id - first),
          got,
          await told(
            "Networking",
            "abortRequest",
            () => {},
            () => N.abortRequest(7)
          ),
          (
            await told(
              "Networking",
              "clearCookies",
              (done: any) => done(true),
              () => N.clearCookies((cleared: boolean) => got.push(cleared))
            )
          )[0].length,
          got
        ];
      }
    },
    {
      id: "StatusBar tells the phone what the last one wants",
      covers: all("StatusBarProps", "animated barStyle hidden"),
      run: async () => {
        const style = ask("StatusBarManager", "setStyle", () => {}),
          hidden = ask("StatusBarManager", "setHidden", () => {});
        const seen: any[] = [];
        const look = async (page?: any) => {
          page?.ids();
          await wait(60);
          seen.push([style.calls.splice(0), hidden.calls.splice(0)]);
        };
        try {
          R.StatusBar.setHidden(false);
          R.StatusBar.setBarStyle("default");
          await look();
          const first = { barStyle: "light-content", hidden: true },
            second = { barStyle: "dark-content", animated: true };
          const page = await mount((turn: number) =>
            create(
              R.View,
              {},
              [first, second, { hidden: false, animated: true }]
                .slice(0, turn + 1)
                .map((bar, key) => create(R.StatusBar, { ...bar, key }))
            )
          );
          await look();
          page.turn();
          await look(page);
          page.turn();
          await look(page);
          return seen;
        } finally {
          style.end();
          hidden.end();
        }
      }
    }
  ];
}
