import { wait, type Case } from "./case.ts";

/* What a program puts over its page or asks of the phone: dialogs, short messages, the
 * clipboard, permissions and the sheet for sharing. */
export type Notices = {
  /** The open dialog: its texts, and its buttons from the start to the end. */
  dialog: () => { title: string; message: string; buttons: string[] } | null;
  press: (button: string) => void;
  /** Go back. A dialog that can't be cancelled stays. */
  back: () => void;
  /** The text on the screen for a moment. */
  toast: () => { text: string; place: string; x: number; y: number } | null;
  /** Wait until that text is gone, and tell whether that took the long time. */
  pass: () => Promise<boolean>;
  close: () => void;
};

export function noticeCases(R: any, open: () => Promise<Notices>): Case[] {
  const all = (owner: string, names: string) =>
    names.split(" ").map((name) => `${owner}.${name}`);
  const using = async (run: (page: Notices) => any) => {
    const page = await open();
    try {
      return await run(page);
    } finally {
      page.close();
    }
  };
  return [
    {
      id: "Alert.alert shows its buttons and tells which one was pressed",
      covers: ["Alert.alert", ...all("AlertButton", "text onPress style")],
      run: () =>
        using(async (page) => {
          const log: string[] = [];
          const button = (text: string, style = "default") => ({
            text,
            style,
            onPress: () => log.push(text)
          });
          const seen: any[] = [page.dialog()];
          R.Alert.alert("Title", "Words", [
            button("later"),
            button("no", "cancel"),
            button("yes", "destructive")
          ]);
          await wait(20);
          seen.push(page.dialog());
          page.press("later");
          await wait(20);
          seen.push(page.dialog());
          R.Alert.alert("", "Only words", [button("no"), button("yes")]);
          await wait(20);
          seen.push(page.dialog());
          page.press("yes");
          await wait(20);
          R.Alert.alert("Plain");
          await wait(20);
          seen.push(page.dialog());
          page.press("OK");
          await wait(20);
          return [...seen, page.dialog(), log];
        })
    },
    {
      id: "Alert.alert can be cancelled",
      covers: all("AlertOptions", "cancelable onDismiss"),
      run: () =>
        using(async (page) => {
          const log: string[] = [];
          for (const cancelable of [undefined, true]) {
            const onDismiss = () => log.push(`dismissed ${cancelable}`);
            R.Alert.alert("Stay", "", [{ text: "ok" }], { cancelable, onDismiss });
            await wait(20);
            page.back();
            await wait(20);
            log.push(page.dialog() ? "open" : "closed");
            if (page.dialog()) {
              page.press("ok");
              await wait(20);
            }
          }
          return log;
        })
    },
    {
      id: "ToastAndroid shows a text for a while",
      covers: all("ToastAndroid", "show showWithGravity showWithGravityAndOffset"),
      run: () =>
        using(async (page) => {
          const T = R.ToastAndroid,
            seen: any[] = [];
          for (const show of [
            () => T.show("short", T.SHORT),
            () => T.showWithGravity("high", T.LONG, T.TOP),
            () => T.showWithGravity("middle", T.SHORT, T.CENTER),
            () => T.showWithGravityAndOffset("moved", T.SHORT, T.BOTTOM, 25, 50)
          ]) {
            show();
            await wait(10);
            seen.push(page.toast());
            seen.push(await page.pass(), page.toast());
          }
          return seen;
        })
    },
    {
      id: "Clipboard keeps a text",
      covers: all("Clipboard", "getString setString"),
      run: async () => {
        const seen: any[] = [];
        for (const text of ["first", "second line\nthird – ü"]) {
          R.Clipboard.setString(text);
          seen.push(await R.Clipboard.getString());
        }
        return seen;
      }
    },
    {
      id: "PermissionsAndroid on a phone that refuses",
      covers: all(
        "PermissionsAndroid",
        "check checkPermission request requestPermission requestMultiple"
      ),
      run: async () => {
        const P = R.PermissionsAndroid,
          { CAMERA, READ_CONTACTS } = P.PERMISSIONS;
        return [
          await P.check(CAMERA),
          await P.checkPermission(CAMERA),
          await P.request(CAMERA),
          await P.requestPermission(CAMERA),
          await P.requestMultiple([CAMERA, READ_CONTACTS])
        ];
      }
    }
  ];
}
