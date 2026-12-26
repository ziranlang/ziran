import type { Case } from "./cases.ts";
export const ldapNames: Case[] = [];
const r = "javax.naming.ldap.Rdn",
  n = "javax.naming.ldap.LdapName",
  str = "java.lang.String",
  obj = "java.lang.Object",
  list = "java.util.List",
  name = "javax.naming.Name";
function group(owner: string, setup: string, rows: string[][]) {
  for (const [sig, expr, op = ""] of rows) {
    const api = owner + "." + sig;
    ldapNames.push({
      id: "ldap-name-" + api,
      api,
      batch: true,
      section: "",
      setup: `String s="";try{${setup}${op}s=""+(${expr});}catch(Exception e){throw new RuntimeException();}`,
      expression: "s"
    });
  }
}
const rd = `var a=new ${r}("uid=71+cn=Ana\\\\, Lee");`;
group(r, rd, [
  [`Rdn(${str})`, "a.getValue()"],
  [`Rdn(${str},${obj})`, `new ${r}("cn"," a+b ").toString()`],
  [
    "Rdn(javax.naming.directory.Attributes)",
    `new ${r}(new javax.naming.directory.BasicAttributes("cn","Lia")).getValue()`
  ],
  [`Rdn(${r})`, `new ${r}(a).toString()`],
  [`compareTo(${obj})`, `a.compareTo(new ${r}("cn=Bob"))`],
  [`equals(${obj})`, `a.equals(new ${r}("CN=ana\\\\, lee+UID=71"))`],
  ["getType()", "a.getType()"],
  ["getValue()", `new ${r}("cn=Jos\\\\c3\\\\a9").getValue()`],
  ["hashCode()", "a.hashCode()"],
  ["size()", "a.size()"],
  ["toAttributes()", 'a.toAttributes().get("UID").get()'],
  ["toString()", "a.toString()"]
]);
const init = `var d=new ${n}("cn=Ana\\\\, Lee, ou=Team,dc=org");var root=new ${n}("DC=org");var leaf=new ${n}("cn=ana\\\\, lee");`,
  extra = `new ${r}("sn","Lee")`;
group(n, init, [
  [`LdapName(${str})`, "d.get(2)"],
  [`LdapName(${list})`, `new ${n}(d.getRdns()).toString()`],
  [`add(int,${str})`, 'd.add(1,"l=Here").toString()'],
  [`add(int,${r})`, `d.add(2,${extra}).toString()`],
  [`add(${str})`, 'd.add("uid=4").toString()'],
  [`add(${r})`, `d.add(${extra}).toString()`],
  ["clone()", "copy.toString()", `var copy=d.clone();d.remove(0);`],
  [`compareTo(${obj})`, "d.compareTo(root)"],
  [`equals(${obj})`, `d.equals(new ${n}("CN=ANA\\\\, LEE,OU=TEAM,DC=ORG"))`],
  ["get(int)", "d.get(0)"],
  ["getAll()", "d.getAll().nextElement()"],
  ["getPrefix(int)", "d.getPrefix(2).toString()"],
  ["getRdn(int)", "d.getRdn(1).getValue()"],
  ["getRdns()", "d.getRdns().get(2).getType()"],
  ["getSuffix(int)", "d.getSuffix(1).toString()"],
  ["hashCode()", "d.hashCode()"],
  ["isEmpty()", "root.isEmpty()", "root.remove(0);"],
  ["remove(int)", 'd.remove(1)+":"+d.toString()'],
  ["size()", "d.size()"],
  ["toString()", "d.toString()"]
]);
for (const t of [list, name]) {
  const suffix = t === list ? ".getRdns()" : "";
  group(n, init, [
    [`addAll(int,${t})`, `root.addAll(0,d${suffix}).toString()`],
    [`addAll(${t})`, `root.addAll(d${suffix}).toString()`],
    [`startsWith(${t})`, `d.startsWith(root${suffix})`],
    [`endsWith(${t})`, `d.endsWith(leaf${suffix})`]
  ]);
}
