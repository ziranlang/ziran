import type { Case } from "./cases.ts";

export const monitorValues: Case[] = [];
const j = "javax.management.",
  mon = j + "monitor.",
  timer = j + "timer.Timer",
  obj = j + "ObjectName",
  str = "java.lang.String",
  num = "java.lang.Number",
  id = "java.lang.Integer",
  name = `var n=new ${obj}("app:key=one");`;

function check(owner: string, sig: string, setup: string, expr: string) {
  const api = owner + "." + sig;
  monitorValues.push({
    api,
    id: "monitor-values-" + api,
    section: "",
    batch: true,
    setup: `String out="";try{${setup}out=""+(${expr});}catch(Exception e){throw new RuntimeException("management failure");}`,
    expression: "out"
  });
}

for (const suffix of ["", "MBean"]) {
  const common = mon + "Monitor" + suffix,
    base = name + `${common} a=new ${mon}CounterMonitor();`,
    added = base + "a.addObservedObject(n);";
  check(
    common,
    `addObservedObject(${obj})`,
    added + "a.addObservedObject(n);",
    "a.getObservedObjects().length"
  );
  check(
    common,
    `removeObservedObject(${obj})`,
    added + "a.removeObservedObject(n);",
    "a.containsObservedObject(n)"
  );
  check(common, `containsObservedObject(${obj})`, added, "a.containsObservedObject(n)");
  check(
    common,
    `setObservedObject(${obj})`,
    added + `a.setObservedObject(new ${obj}("app:key=two"));`,
    "a.containsObservedObject(n)"
  );
  check(common, "getObservedObjects()", added, "a.getObservedObjects()[0].toString()");
  check(common, "getObservedObject()", added, "a.getObservedObject().toString()");
  for (const [key, type, val] of [
    ["ObservedAttribute", str, '"Count"'],
    ["GranularityPeriod", "long", "750"]
  ]) {
    check(common, `set${key}(${type})`, base + `a.set${key}(${val});`, `a.get${key}()`);
    check(common, `get${key}()`, base, `a.get${key}()`);
  }
  check(common, "isActive()", added, "a.isActive()");
  for (const kind of ["Gauge", "Counter", "String"]) {
    const cls = kind + "Monitor",
      owner = mon + cls + suffix,
      setup = name + `${owner} a=new ${mon + cls}();`,
      observed = setup + "a.addObservedObject(n);";
    if (!suffix) {
      check(owner, cls + "()", setup, "a.getObservedObjects().length");
      check(
        owner,
        "getNotificationInfo()",
        setup,
        "a.getNotificationInfo()[0].getNotifTypes().length"
      );
    }
    for (const arg of ["", "n"]) {
      check(
        owner,
        `getDerivedGauge(${arg ? obj : ""})`,
        arg && kind !== "String" ? observed : setup,
        `a.getDerivedGauge(${arg})`
      );
      check(
        owner,
        `getDerivedGaugeTimeStamp(${arg ? obj : ""})`,
        arg ? observed : setup,
        `a.getDerivedGaugeTimeStamp(${arg})>0`
      );
    }
    const props =
      kind === "Gauge"
        ? ["NotifyHigh", "NotifyLow", "DifferenceMode"]
        : kind === "String"
          ? ["NotifyDiffer", "NotifyMatch", "StringToCompare"]
          : [
              "DifferenceMode",
              "Notify",
              "InitThreshold",
              "Offset",
              "Modulus",
              "Threshold"
            ];
    for (const prop of props) {
      const type =
          prop === "StringToCompare"
            ? str
            : /Threshold|Offset|Modulus/.test(prop)
              ? num
              : "boolean",
        value = type === str ? '"target"' : type === num ? "17" : "true";
      check(
        owner,
        `set${prop}(${type})`,
        observed + `a.set${prop}(${value});`,
        `a.get${prop}()`
      );
      check(owner, `get${prop}()`, observed, `a.get${prop}()`);
    }
    if (kind === "Gauge") {
      const thresholds = setup + "a.setThresholds(17,-4);";
      check(
        owner,
        `setThresholds(${num},${num})`,
        thresholds,
        'a.getLowThreshold()+"/"+a.getHighThreshold()'
      );
      for (const side of ["Low", "High"]) {
        check(owner, `get${side}Threshold()`, thresholds, `a.get${side}Threshold()`);
      }
    }
    if (kind === "Counter") {
      check(
        owner,
        `getThreshold(${obj})`,
        observed + "a.setInitThreshold(14);",
        "a.getThreshold(n)"
      );
    }
  }
  const owner = timer + suffix,
    start = `${owner} a=new ${timer}();`,
    args = '"alarm","early","details",new java.util.Date(4102444800000L)',
    params = `${str},${str},java.lang.Object,java.util.Date`,
    record = start + `var k=a.addNotification(${args},120,7,true);`;
  if (!suffix) {
    check(owner, "Timer()", start, "a.isEmpty()");
    check(
      owner,
      "getNotificationInfo()",
      record,
      "a.getNotificationInfo()[0].getNotifTypes()[0]"
    );
  }
  for (const [tail, values, test] of [
    ["", "", "getNotificationMessage"],
    [",long", ",120", "getPeriod"],
    [",long,long", ",120,7", "getNbOccurences"],
    [",long,long,boolean", ",120,7,true", "getFixedRate"]
  ]) {
    check(
      owner,
      `addNotification(${params + tail})`,
      start + `var k=a.addNotification(${args + values});`,
      `a.${test}(k)`
    );
  }
  for (const key of [
    "Period",
    "NbOccurences",
    "FixedRate",
    "NotificationMessage",
    "NotificationType",
    "NotificationUserData",
    "Date"
  ]) {
    check(
      owner,
      `get${key}(${id})`,
      record,
      `a.get${key}(k)` + (key === "Date" ? ".getTime()" : "")
    );
  }
  for (const method of [
    "isActive",
    "isEmpty",
    "getNbNotifications",
    "getSendPastNotifications",
    "getAllNotificationIDs"
  ]) {
    check(
      owner,
      method + "()",
      record,
      `a.${method}()` + (method === "getAllNotificationIDs" ? ".size()" : "")
    );
  }
  check(
    owner,
    `getNotificationIDs(${str})`,
    record,
    'a.getNotificationIDs("alarm").size()'
  );
  check(
    owner,
    "setSendPastNotifications(boolean)",
    record + "a.setSendPastNotifications(true);",
    "a.getSendPastNotifications()"
  );
  for (const [sig, call] of [
    ["removeAllNotifications()", "removeAllNotifications()"],
    [`removeNotification(${id})`, "removeNotification(k)"],
    [`removeNotifications(${str})`, 'removeNotifications("alarm")']
  ]) {
    check(owner, sig, record + `a.${call};`, "a.isEmpty()");
  }
}
const notice = timer + "Notification",
  created = `var a=new ${notice}("tick","clock",3,123,"ring",42);`;
check(
  notice,
  `TimerNotification(${str},java.lang.Object,long,long,${str},${id})`,
  created,
  "a.getMessage()"
);
check(notice, "getNotificationID()", created, "a.getNotificationID()");
const lang = "java.lang.management.",
  usage = lang + "MemoryUsage",
  memory = lang + "MemoryNotificationInfo",
  lock = lang + "LockInfo",
  monitor = lang + "MonitorInfo";
for (const [owner, sig, args, names] of [
  [
    usage,
    "long,long,long,long",
    "-1,1536,2048,4096",
    "getInit getUsed getCommitted getMax toString"
  ],
  [
    memory,
    `${str},${usage},long`,
    `"eden",new ${usage}(0,8,32,64),13`,
    "getCount getPoolName getUsage"
  ],
  [
    lock,
    `${str},int`,
    '"demo.Lock",43981',
    "getClassName getIdentityHashCode toString"
  ],
  [
    monitor,
    `${str},int,int,java.lang.StackTraceElement`,
    '"demo.Sync",42,-1,null',
    "getLockedStackDepth getLockedStackFrame"
  ]
]) {
  const setup = `var a=new ${owner}(${args});`;
  check(
    owner,
    `${owner.slice(lang.length)}(${sig})`,
    setup,
    `a.${names.split(" ")[0]}()`
  );
  for (const method of names.split(" ")) {
    check(
      owner,
      method + "()",
      setup,
      `a.${method}()` + (method === "getUsage" ? ".getUsed()" : "")
    );
  }
}
