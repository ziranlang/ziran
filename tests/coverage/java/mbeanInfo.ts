import type { Case } from "./cases.ts";

export const mbeanInfo: Case[] = [];
const pkg = "javax.management.",
  str = "java.lang.String",
  obj = "java.lang.Object",
  descriptor = pkg + "Descriptor",
  param = pkg + "MBeanParameterInfo",
  typed = `new ${pkg}ImmutableDescriptor(new String[]{"unit=seconds"})`;

function check(owner: string, signature: string, setup: string, expression: string) {
  const api = owner + "." + signature;
  mbeanInfo.push({
    api,
    id: "mbean-info-" + api,
    section: "",
    batch: true,
    setup,
    expression
  });
}

for (const [type, types, args, methods] of [
  [
    "Feature",
    [str, str],
    '"id","identifier"',
    ["getName", "getDescription", "getDescriptor"]
  ],
  ["Parameter", [str, str, str], '"timeout","int","wait time"', ["getType"]],
  [
    "Attribute",
    [str, str, str, "boolean", "boolean", "boolean"],
    '"enabled","boolean","switch",true,false,true',
    ["getType", "isReadable", "isWritable", "isIs"]
  ],
  [
    "Notification",
    [str + "[]", str, str],
    'new String[]{"create","replace"},"Change","state"',
    ["getNotifTypes"]
  ],
  ["Constructor", [str, str, param + "[]"], '"Bean","new bean",null', ["getSignature"]],
  [
    "Operation",
    [str, str, param + "[]", str, "int"],
    '"read","load value",null,"int",0',
    ["getSignature", "getReturnType", "getImpact"]
  ],
  [
    "",
    [
      str,
      str,
      ...["Attribute", "Constructor", "Operation", "Notification"].map(
        (t) => pkg + "MBean" + t + "Info[]"
      )
    ],
    '"Bean","model",null,null,null,null',
    [
      "getClassName",
      "getDescription",
      "getAttributes",
      "getConstructors",
      "getOperations",
      "getNotifications",
      "getDescriptor"
    ]
  ]
] as const) {
  const simple = "MBean" + type + "Info",
    owner = pkg + simple,
    make = `new ${owner}(${args},${typed})`,
    setup = `var a=${make};`;
  for (const withDescriptor of [false, true]) {
    check(
      owner,
      simple +
        "(" +
        [...types, ...(withDescriptor ? [descriptor] : [])].join(",") +
        ")",
      `var x=new ${owner}(${args}${withDescriptor ? "," + typed : ""});`,
      'x.getDescription()+"/"+x.getDescriptor().getFieldNames().length'
    );
  }
  for (const op of methods) {
    const suffix =
      op === "getDescriptor"
        ? '.getFieldValue("unit")'
        : op === "getNotifTypes"
          ? "[1]"
          : [
                "getAttributes",
                "getConstructors",
                "getOperations",
                "getNotifications",
                "getSignature"
              ].includes(op)
            ? ".length"
            : "";
    check(owner, op + "()", setup, `a.${op}()${suffix}`);
  }
  check(
    owner,
    `equals(${obj})`,
    setup,
    `a.equals(${make}) && !a.equals(new ${owner}(${args}))`
  );
  check(owner, "hashCode()", setup, `a.hashCode()`);
  if (type !== "Feature") {
    check(owner, "clone()", setup, "a.clone()!=a && a.equals(a.clone())");
    check(owner, "toString()", setup, `a.toString()`);
  }
}
