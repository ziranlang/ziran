import type { Case } from "./cases.ts";

export const jmxListeners: Case[] = [];

function check(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  jmxListeners.push({
    api,
    id: "notification-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception ex){throw new RuntimeException("notification failure");}`,
    expression: "out"
  });
}

const j = "javax.management.",
  base = j + "NotificationBroadcaster",
  support = base + "Support",
  emitter = j + "NotificationEmitter",
  info = j + "MBeanNotificationInfo",
  listener = j + "NotificationListener",
  filter = j + "NotificationFilter",
  note = j + "Notification",
  args = `${listener},${filter},java.lang.Object`;
const make = `var b=new ${support}();`,
  metadata = `var data=new ${info}[]{new ${info}(new String[]{"tick"},"Clock","events")};`,
  init = `int[] log=new int[]{0};${listener} l=(n,h)->{log[0]+=1;};${filter} f=n->n.getSequenceNumber()==1;var e=new ${note}("tick","src",1);`,
  send = "b.sendNotification(e);",
  add = 'a.addNotificationListener(l,f,"key");';
check(
  support,
  "NotificationBroadcasterSupport()",
  make,
  "b.getNotificationInfo().length"
);
check(
  support,
  `NotificationBroadcasterSupport(${info}[])`,
  metadata +
    `var b=new ${support}(data);data[0]=new ${info}(new String[]{"other"},"New","changed");`,
  "b.getNotificationInfo()[0].getName()"
);
for (const owner of [base, support, emitter]) {
  const start = make + init + `${owner} a=b;`;
  if (owner !== emitter) {
    check(owner, `addNotificationListener(${args})`, start + add + send, "log[0]");
    check(
      owner,
      `removeNotificationListener(${listener})`,
      start + add + add + "a.removeNotificationListener(l);" + send,
      "log[0]"
    );
    check(
      owner,
      "getNotificationInfo()",
      metadata + `${owner} a=new ${support}(data);`,
      "a.getNotificationInfo().length"
    );
  }
  if (owner !== base) {
    check(
      owner,
      `removeNotificationListener(${args})`,
      start + add + add + 'a.removeNotificationListener(l,f,"key");' + send,
      "log[0]"
    );
  }
}
check(
  support,
  `sendNotification(${note})`,
  make +
    init +
    "b.addNotificationListener(l,f,null);" +
    send +
    `b.sendNotification(new ${note}("other","src",2));`,
  "log[0]"
);
check(
  listener,
  `handleNotification(${note},java.lang.Object)`,
  init + "l.handleNotification(e,null);",
  "log[0]"
);
check(filter, `isNotificationEnabled(${note})`, init, "f.isNotificationEnabled(e)");
