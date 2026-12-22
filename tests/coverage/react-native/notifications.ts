import { fails, type Case } from "./case.ts";

const remote: any = {
  remote: true,
  notificationId: "id-1",
  aps: {
    alert: { title: "Title", body: "Body" },
    sound: "bell",
    badge: 3,
    category: "news",
    "content-available": 1,
    "thread-id": "thread-7"
  },
  extra: "value",
  nested: { a: 1 }
};
const local: any = {
  applicationIconBadgeNumber: 2,
  soundName: "chime",
  alertBody: "Hello",
  category: "local",
  userInfo: { key: "data" }
};
const read = (note: any): any => [
  note.getAlert(),
  note.getMessage(),
  note.getSound(),
  note.getBadgeCount(),
  note.getCategory(),
  note.getContentAvailable(),
  note.getThreadID(),
  note.getData()
];
const getters = [
  "PushNotificationIOS.getAlert",
  "PushNotificationIOS.getMessage",
  "PushNotificationIOS.getSound",
  "PushNotificationIOS.getBadgeCount",
  "PushNotificationIOS.getCategory",
  "PushNotificationIOS.getContentAvailable",
  "PushNotificationIOS.getThreadID",
  "PushNotificationIOS.getData"
];

export const notifications = (R: any): Case[] => [
  {
    id: "PushNotificationIOS.remote",
    covers: getters,
    run: () => read(new R.PushNotificationIOS(remote))
  },
  {
    id: "PushNotificationIOS.local",
    covers: getters,
    run: () => read(new R.PushNotificationIOS(local))
  },
  {
    id: "AppState.addEventListener",
    covers: ["AppState.addEventListener"],
    run: () => {
      const log: any[] = [];
      const listen = (type: any): any =>
        R.AppState.addEventListener(type, (value: any) =>
          log.push(type + " " + (value ?? "none"))
        );
      const subscriptions: any[] = ["change", "memoryWarning", "blur", "focus"].map(
        listen
      );
      const E: any = R.DeviceEventEmitter;
      E.emit("appStateDidChange", { app_state: "background" });
      E.emit("memoryWarning");
      E.emit("appStateFocusChange", false);
      E.emit("appStateFocusChange", true);
      subscriptions.forEach((item: any) => item.remove());
      E.emit("appStateDidChange", { app_state: "active" });
      E.emit("appStateFocusChange", true);
      return log;
    }
  },
  {
    id: "AppState.addEventListener.unknown",
    covers: ["AppState.addEventListener"],
    run: () => fails(() => R.AppState.addEventListener("nothing", () => true))
  }
];
