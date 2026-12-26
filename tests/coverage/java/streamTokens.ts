import type { Case } from "./cases.ts";
export const streamTokens: Case[] = [];
const owner = "java.io.StreamTokenizer";
for (const [sig, text, config, expr] of [
  ["StreamTokenizer(java.io.InputStream)", "AZ", "", "s.sval"],
  ["StreamTokenizer(java.io.Reader)", "café", "", "s.sval"],
  ["commentChar(int)", "#abc\r\nactual", "s.commentChar(35);", "s.sval"],
  [
    "eolIsSignificant(boolean)",
    "\r\nhello",
    "s.eolIsSignificant(true);",
    's.ttype+":"+s.nextToken()+":"+s.sval'
  ],
  ["lineno()", "\r\na\n\rb", "", 's.lineno()+":"+s.nextToken()+":"+s.lineno()'],
  ["lowerCaseMode(boolean)", "QuIet-42", "s.lowerCaseMode(true);", "s.sval"],
  [
    "nextToken()",
    "A -12.75!",
    "",
    's.ttype+":"+s.nextToken()+":"+(int)(100*s.nval)+":"+s.nextToken()'
  ],
  ["nval", "-.5", "", "(int)(100*s.nval)"],
  [
    "ordinaryChar(int)",
    "/next",
    "s.ordinaryChar(47);",
    's.ttype+":"+s.nextToken()+":"+s.sval'
  ],
  [
    "ordinaryChars(int,int)",
    "abc",
    "s.ordinaryChars(97,122);",
    's.ttype+":"+s.nextToken()'
  ],
  ["parseNumbers()", "-21.5", "s.resetSyntax();s.parseNumbers();", "(int)(10*s.nval)"],
  [
    "pushBack()",
    "one two",
    "s.nextToken();s.pushBack();",
    's.sval+":"+s.nextToken()+":"+s.sval'
  ],
  ["quoteChar(int)", "|a b\\141|", "s.quoteChar(124);", "s.sval"],
  ["resetSyntax()", " b", "s.resetSyntax();", 's.ttype+":"+s.nextToken()'],
  [
    "slashSlashComments(boolean)",
    "//skip\nword",
    "s.ordinaryChar(47);s.slashSlashComments(true);",
    "s.sval"
  ],
  [
    "slashStarComments(boolean)",
    "/*one\r\ntwo*/word",
    "s.slashStarComments(true);",
    's.sval+":"+s.lineno()'
  ],
  ["sval", '"quiet room"', "", "s.sval"],
  ["toString()", "\nword", "", "s.toString()"],
  ["ttype", "42", "", "s.ttype"],
  ["whitespaceChars(int,int)", ":::a", "s.whitespaceChars(58,58);", "s.sval"],
  ["wordChars(int,int)", "a_b", "s.wordChars(95,95);", "s.sval"]
]) {
  const api = owner + "." + sig,
    stream = sig.endsWith("(java.io.InputStream)")
      ? "new java.io.ByteArrayInputStream(new byte[]{65,90})"
      : `new java.io.StringReader(${JSON.stringify(text)})`;
  streamTokens.push({
    id: "stream-tokens-" + api,
    ...(sig.includes("(") ? { api } : { field: api }),
    section: "",
    batch: true,
    setup: `String value="";try{var s=new ${owner}(${stream});${config}s.nextToken();value=""+(${expr});}catch(Exception e){throw new RuntimeException("tokenization failed");}`,
    expression: "value"
  });
}
