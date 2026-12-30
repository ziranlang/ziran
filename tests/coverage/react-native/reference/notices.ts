import type { Notices } from "../notices.ts";

/* The stand-in phone in host.cjs keeps what it was asked to show. */
export async function noticePage(): Promise<Notices> {
  const { phone } = globalThis as any;
  const names = ["buttonNeutral", "buttonNegative", "buttonPositive"];
  return {
    close: () => {},
    dialog: () => {
      if (!phone.dialog) {
        return null;
      }
      const { config } = phone.dialog;
      return {
        title: config.title,
        message: config.message,
        buttons: names.map((name) => config[name]).filter(Boolean)
      };
    },
    press: (button) => {
      const { config, act } = phone.dialog;
      phone.dialog = null;
      act(
        "clicked",
        names.find((name) => config[name] === button)!
      );
    },
    back: () => {
      const { config, act } = phone.dialog;
      if (config.cancelable) {
        phone.dialog = null;
        act("dismissed");
      }
    },
    toast: () => {
      if (!phone.toast) {
        return null;
      }
      const [text, , gravity = 81, x = 0, y = 0] = phone.toast;
      const place = gravity === 49 ? "top" : gravity === 17 ? "center" : "bottom";
      return { text, place, x, y };
    },
    pass: async () => {
      const long = phone.toast[1] === 1;
      phone.toast = null;
      return long;
    }
  };
}
