import type { Case } from "./cases.ts";

export const nameResults: Case[] = [];
const pkg = "javax.naming.",
  name = pkg + "Name",
  composite = pkg + "CompositeName",
  result = pkg + "spi.ResolveResult",
  problem = pkg + "NamingException",
  link = pkg + "LinkException",
  proceed = pkg + "CannotProceedException",
  mod = pkg + "directory.AttributeModificationException",
  control = pkg + "ldap.Control",
  basic = pkg + "ldap.BasicControl",
  sort = pkg + "ldap.SortKey",
  state = pkg + "spi.DirStateFactory.Result",
  str = "java.lang.String",
  obj = "java.lang.Object";

function group(owner: string, init: string, rows: string[][]) {
  for (const [sig, expr, op = ""] of rows) {
    const api = owner + "." + sig;
    nameResults.push({
      api,
      id: "name-result-" + api,
      batch: true,
      section: "",
      setup: `String value="";try{${init}${op}value=""+(${expr});}catch(Exception e){throw new RuntimeException("name test failed");}`,
      expression: "value"
    });
  }
}

const path = `var n=new ${composite}("one/two");`,
  tail = "a.setRemainingName(n);",
  resolved = 'a.setResolvedObj("found");';
for (const owner of [result, problem]) {
  const init =
    path +
    (owner === result
      ? `var a=new ${owner}("item",n);`
      : `var a=new ${owner}("lookup");`);
  group(owner, init, [
    ["getRemainingName()", "a.getRemainingName().get(1)", tail],
    ["getResolvedObj()", "a.getResolvedObj()", resolved],
    [
      "setRemainingName(" + name + ")",
      "a.getRemainingName().size()",
      tail + 'n.add("three");'
    ],
    ["setResolvedObj(" + obj + ")", "a.getResolvedObj()", resolved],
    [
      "appendRemainingComponent(" + str + ")",
      "a.getRemainingName().get(2)",
      tail + 'a.appendRemainingComponent("a/b");'
    ],
    [
      "appendRemainingName(" + name + ")",
      "a.getRemainingName().toString()",
      tail + "a.appendRemainingName(n);"
    ]
  ]);
}
group(result, path, [
  [
    "ResolveResult(java.lang.Object,java.lang.String)",
    `new ${result}("item","a/b").getRemainingName().size()`
  ],
  [
    "ResolveResult(java.lang.Object,javax.naming.Name)",
    `new ${result}("item",n).getResolvedObj()`
  ]
]);
for (const owner of [problem, link, proceed, mod]) {
  const simple = owner.split(".").pop();
  group(owner, "", [
    [simple + "()", `new ${owner}().getMessage()==null`],
    [simple + "(" + str + ")", `new ${owner}("bad").getMessage()`]
  ]);
}
const cause = 'var c=new java.io.IOException("failed");';
group(problem, path + `var a=new ${problem}("lookup");`, [
  ["getExplanation()", "a.getExplanation()"],
  ["getResolvedName()", "a.getResolvedName().get(0)", "a.setResolvedName(n);"],
  [
    "setResolvedName(" + name + ")",
    "a.getResolvedName().size()",
    "a.setResolvedName(n);n.remove(1);"
  ],
  ["getCause()", "a.getCause()==c", cause + "a.setRootCause(c);"],
  ["getRootCause()", "a.getRootCause()==c", cause + "a.initCause(c);"],
  ["initCause(java.lang.Throwable)", "a.initCause(c)==a", cause],
  [
    "setRootCause(java.lang.Throwable)",
    "a.getRootCause().getMessage()",
    cause + "a.setRootCause(c);"
  ],
  ["toString()", "a.toString()", tail + cause + "a.setRootCause(c);"],
  ["toString(boolean)", "a.toString(true)", resolved + tail]
]);
const init = path + `var a=new ${link}("link");`;
for (const [key, type, v] of [
  ["Explanation", str, '"detail"'],
  ["RemainingName", name, "n"],
  ["ResolvedName", name, "n"],
  ["ResolvedObj", obj, '"entry"']
]) {
  const op = `a.setLink${key}(${v});`,
    expr = `a.getLink${key}().toString()`;
  group(link, init, [
    [`getLink${key}()`, expr, op],
    [`setLink${key}(${type})`, expr, op + (type === name ? 'n.add("after");' : "")]
  ]);
}
group(link, init, [
  ["toString()", "a.toString()", "a.setLinkRemainingName(n);"],
  ["toString(boolean)", "a.toString(true)", 'a.setLinkResolvedObj("record");']
]);
for (const [key, type, v] of [
  ["AltName", name, "n"],
  ["RemainingNewName", name, "n"],
  ["Environment", "java.util.Hashtable", "null"],
  ["AltNameCtx", pkg + "Context", "null"]
]) {
  const op = `a.set${key}(${v});`,
    expr = `a.get${key}()` + (v === "null" ? "==null" : ".size()");
  group(proceed, path + `var a=new ${proceed}();`, [
    [`get${key}()`, expr, op],
    [`set${key}(${type})`, expr, op + (v === "n" ? 'n.add("three");' : "")]
  ]);
}
const change = pkg + "directory.ModificationItem";
group(
  mod,
  `var a=new ${mod}("change");${change}[] edits={new ${change}(1,new javax.naming.directory.BasicAttribute("key","v"))};a.setUnexecutedModifications(edits);`,
  [
    ["getUnexecutedModifications()", "a.getUnexecutedModifications().length"],
    [
      "setUnexecutedModifications(" + change + "[])",
      "a.getUnexecutedModifications()[0].getModificationOp()"
    ],
    ["toString()", "a.toString()"]
  ]
);
for (const owner of [basic, control]) {
  group(owner, `${owner} a=new ${basic}("1.2.3",true,new byte[]{7,8});`, [
    ["getEncodedValue()", "a.getEncodedValue()[1]"],
    ["getID()", "a.getID()"],
    ["isCritical()", "a.isCritical()"]
  ]);
}
group(basic, "", [
  ["BasicControl(java.lang.String)", `new ${basic}("a").isCritical()`],
  [
    "BasicControl(java.lang.String,boolean,byte[])",
    `new ${basic}("b",true,new byte[]{9}).getEncodedValue()[0]`
  ]
]);
group(sort, `var a=new ${sort}("name",false,"rule");`, [
  ["SortKey(java.lang.String)", `new ${sort}("sort").isAscending()`],
  ["SortKey(java.lang.String,boolean,java.lang.String)", "a.getMatchingRuleID()"],
  ["isAscending()", "a.isAscending()"],
  ["getAttributeID()", "a.getAttributeID()"],
  ["getMatchingRuleID()", "a.getMatchingRuleID()"]
]);
group(
  state,
  `var attrs=new javax.naming.directory.BasicAttributes("code","abc");var a=new ${state}("value",attrs);`,
  [
    [
      "Result(java.lang.Object,javax.naming.directory.Attributes)",
      "a.getAttributes()==attrs"
    ],
    ["getObject()", "a.getObject()"],
    ["getAttributes()", 'a.getAttributes().get("code").get()']
  ]
);

// Construction through a concrete class must retain its name when the error
// is caught by a base type. Mutate the original name after assigning it.
for (const [parent, children] of [
  [
    problem,
    [
      "Communication",
      "Configuration",
      "ContextNotEmpty",
      "InsufficientResources",
      "InterruptedNaming",
      "InvalidName",
      "LimitExceeded",
      "NameAlreadyBound",
      "NameNotFound",
      "NoInitialContext",
      "NotContext",
      "OperationNotSupported",
      "PartialResult",
      "ServiceUnavailable",
      "directory.AttributeInUse",
      "directory.InvalidAttributeIdentifier",
      "directory.InvalidAttributeValue",
      "directory.InvalidAttributes",
      "directory.InvalidSearchControls",
      "directory.InvalidSearchFilter",
      "directory.NoSuchAttribute",
      "directory.SchemaViolation"
    ]
  ],
  [
    pkg + "NamingSecurityException",
    ["Authentication", "AuthenticationNotSupported", "NoPermission"]
  ],
  [pkg + "LimitExceededException", ["SizeLimitExceeded", "TimeLimitExceeded"]],
  [link, ["MalformedLink", "LinkLoop"]]
] as const) {
  for (const child of children) {
    const owner = pkg + child + "Exception";
    const ctor = owner.split(".").at(-1)!;
    const caught = `boolean caught=false;try{throw a;}catch(${parent} expected){caught=expected==a;}`;
    group(owner, path, [
      [
        `${ctor}()`,
        'caught+"/"+(a.getExplanation()==null)+"/"+a.toString()',
        `var a=new ${owner}();${caught}a.setRemainingName(n);n.add("later");`
      ],
      [
        `${ctor}(${str})`,
        'a.getExplanation()+"/"+(a.getCause()==c)+"/"+a.toString()',
        `var a=new ${owner}("lookup");${cause}a.setRootCause(c);` +
          (parent === link ? "a.setLinkRemainingName(n);" : "a.setRemainingName(n);")
      ]
    ]);
  }
}
const enumeration = pkg + "NamingEnumeration";
group(
  enumeration,
  `var attr=new javax.naming.directory.BasicAttribute("color","red",true);attr.add("green");${enumeration} a=attr.getAll();`,
  [
    [
      "hasMore()",
      'before+"/"+a.hasMore()',
      "boolean before=a.hasMore();a.next();a.next();"
    ],
    ["next()", 'a.next()+"/"+a.next()'],
    [
      "close()",
      'closed+"/"+attr.getAll().next()',
      "a.next();a.close();a.close();boolean closed=false;try{a.hasMore();}catch(NullPointerException e){closed=true;}"
    ]
  ]
);
