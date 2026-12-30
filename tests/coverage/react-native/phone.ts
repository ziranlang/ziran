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
