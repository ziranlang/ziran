import type { Case } from "./cases.ts";

export const messageFormats: Case[] = [];
const choice = "java.text.ChoiceFormat",
  message = "java.text.MessageFormat",
  str = "java.lang.String",
  obj = "java.lang.Object",
  fmt = "java.text.Format",
  locale = "java.util.Locale",
  pos = "java.text.ParsePosition",
  buf = "java.lang.StringBuffer,java.text.FieldPosition";

function add(owner: string, signature: string, setup: string, expression: string) {
  const api = owner + "." + signature;
  messageFormats.push({
    api,
    id: "message-format-" + api,
    batch: true,
    section: "",
    setup,
    expression
  });
}

const branches = '"0#none|1#one|1<many"',
  init = `var c=new ${choice}(${branches});`,
  arrays = 'new double[]{0,2,5},new String[]{"low","medium","high"}';

function branch(sig: string, expr: string, before = "", setup = init) {
  add(choice, sig, setup + before, expr);
}

branch(`ChoiceFormat(${str})`, 'c.format(0)+"/"+c.format(1)+"/"+c.format(1.01)');
branch(
  `ChoiceFormat(double[],${str}[])`,
  "c.format(4)",
  `var c=new ${choice}(${arrays});`,
  ""
);
branch(
  `applyPattern(${str})`,
  'c.format(-1)+"/"+c.format(0)',
  `c.applyPattern("-∞#negative|0#'zero|more'");`
);
branch("toPattern()", "c.toPattern()");
branch(
  "getFormats()",
  "c.getFormats()[1].toString()",
  'var a=c.getFormats();a[1]="wrong";'
);
branch("getLimits()", "c.getLimits()[2]>1", "var a=c.getLimits();a[2]=0;");
branch(`setChoices(double[],${str}[])`, "c.format(5)", `c.setChoices(${arrays});`);
branch("clone()", "c.equals(a)", 'var a=c.clone();c.applyPattern("0#changed");');
branch(`equals(${obj})`, `c.equals(new ${choice}(${branches}))`);
branch("hashCode()", "c.hashCode()");
for (const [kind, value] of [
  ["long", "4294967298L"],
  ["double", "1.0"]
]) {
  branch(
    `format(${kind},${buf})`,
    "out.toString()",
    `var out=new StringBuffer("count=");c.format(${value},out,new java.text.FieldPosition(0));`
  );
}
branch(
  `parse(${str},${pos})`,
  '(v.doubleValue()>1)+"/"+p.getIndex()',
  `var p=new ${pos}(2);var v=c.parse("__many!",p);`
);
for (const [signature, expression] of [
  ["nextDouble(double)", `${choice}.nextDouble(1.0)==Math.nextUp(1.0)`],
  [
    "nextDouble(double,boolean)",
    `${choice}.nextDouble(-2.0,false)==Math.nextDown(-2.0)`
  ],
  ["previousDouble(double)", `${choice}.previousDouble(1.0)==Math.nextDown(1.0)`]
]) {
  add(choice, signature, "", expression);
}
const basic = `var m=new ${message}("{1} / {0} / {1}",${locale}.US);`,
  values = 'new Object[]{"red","blue"}',
  numeric = `var m=new ${message}("{1} {0,number,integer} {0,number,percent}",${locale}.US);`,
  numbers = 'new Object[]{0.25,"rate"}';

function msg(sig: string, expr: string, before = "", setup = basic) {
  add(message, sig, setup + before, expr);
}

msg(
  `MessageFormat(${str})`,
  `m.format(${values})`,
  `var m=new ${message}("''{1}'' '{0}'");`,
  ""
);
msg(`MessageFormat(${str},${locale})`, `m.format(${numbers})`, "", numeric);
msg(
  `applyPattern(${str})`,
  "m.format(new Object[]{3})",
  `m.applyPattern("{0,choice,0#empty|1#one|1<{0,number,integer} items}");`
);
msg("toPattern()", "m.toPattern()");
msg("getLocale()", "m.getLocale().getCountry()");
msg(
  `setLocale(${locale})`,
  "m.format(new Object[]{12.5})",
  `m.setLocale(${locale}.GERMANY);m.applyPattern("{0,number}");`
);
msg(`format(${str},${obj}[])`, `${message}.format("{1}, {0}!",${values})`, "", "");
for (const type of [obj, obj + "[]"]) {
  msg(
    `format(${type},${buf})`,
    'out.toString()+"/"+p.getBeginIndex()+"/"+p.getEndIndex()',
    `${type.split(".").pop()} a=${values};var out=new StringBuffer("X=");var p=new java.text.FieldPosition(java.text.MessageFormat.Field.ARGUMENT);m.format(a,out,p);`
  );
}
msg(
  "getFormats()",
  '(m.getFormats()[1]!=null)+"/"+m.getFormats().length',
  "var a=m.getFormats();a[1]=null;",
  numeric
);
msg(
  "getFormatsByArgumentIndex()",
  "m.getFormatsByArgumentIndex()[0].format(0.25)",
  "",
  numeric
);
for (const byId of [true, false]) {
  for (const plural of [true, false]) {
    const name = `setFormat${plural ? "s" : ""}${byId ? "ByArgumentIndex" : ""}`;
    const signature = plural ? `${fmt}[]` : `int,${fmt}`;
    const args = plural ? "formats" : "0,c";
    msg(
      `${name}(${signature})`,
      "m.format(new Object[]{0,2})",
      init +
        (plural ? "var formats=m.getFormats();formats[0]=c;" : "") +
        `m.${name}(${args});`
    );
  }
}
msg("clone()", "m.equals(copy)", 'var copy=m.clone();m.applyPattern("X");');
msg(`equals(${obj})`, "m.equals(m.clone())", "", numeric);
msg("hashCode()", "m.hashCode()");
const parsing = `var m=new ${message}("<{1}>:{0}!");`;
msg(
  `parse(${str})`,
  "s",
  'var s="";try{var a=m.parse("<left>:right!");s=a[0]+"/"+a[1];}catch(Exception e){s="failed";}',
  parsing
);
msg(
  `parse(${str},${pos})`,
  'a[1]+"/"+a[0]+"/"+p.getIndex()',
  `var p=new ${pos}(2);var a=m.parse("__<one>:two!tail",p);`,
  parsing
);
msg(
  `parseObject(${str},${pos})`,
  '(a==null)+"/"+p.getIndex()+"/"+p.getErrorIndex()',
  `var p=new ${pos}(2);var a=m.parseObject("__<missing",p);`,
  parsing
);
for (const owner of ["java.text.NumberFormat", "java.text.DecimalFormat"]) {
  const n =
    owner === "java.text.NumberFormat"
      ? `var n=${owner}.getNumberInstance(${locale}.US);`
      : `var n=new ${owner}("'USD '0.00");`;
  add(
    owner,
    "hashCode()",
    n + "int h=n.hashCode();n.setMaximumIntegerDigits(8);",
    'h+"/"+n.hashCode()'
  );
}
add(
  "java.text.NumberFormat",
  `parse(${str})`,
  `var n=java.text.NumberFormat.getNumberInstance(${locale}.US);var t="";try{t=""+n.parse("-1,234.25x");}catch(Exception e){t="error";}`,
  "t"
);
