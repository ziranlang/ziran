// Patterns that ziran/javascript/regexp is known to answer differently from Node. The
// last item is its own answer, so that a change of any of them is noticed.
const rejected = "SyntaxError";
const cases = [
  // Different lone surrogates are the same to a reference: Node has no match.
  ["(.)\\1", "u", "\ud800\ud801", "0:<d800><d801>,<d800>"],
  // A counted loop whose body prefers to match nothing: Node has "aa,a".
  ["(a??){1,3}", "", "aaaa", "0:,"],
  // One name in two alternatives: Test262 wants it, Node 22 refuses it.
  ["(?<a>a)|(?<a>b)", "", "b", "0:b,u,b"],
  // A set of strings that ignores case: Node finds nothing.
  ["[\\q{KM|x}]", "iv", "X", "0:X"],
  // Properties that need other tables.
  ["\\p{Changes_When_NFKC_Casefolded}", "u", "a", rejected],
  ["\\p{RGI_Emoji}", "v", "a", rejected],
  ["\\p{Basic_Emoji}", "v", "a", rejected]
];
const show = (v) =>
  v === undefined
    ? "u"
    : [...v]
        .map((c) => {
          const n = c.codePointAt(0);
          return n > 126 || n < 32 ? "<" + n.toString(16) + ">" : c;
        })
        .join("");
for (const [pattern, flags, subject, expected] of cases) {
  let answer;
  try {
    const found = new RegExp(pattern, flags).exec(subject);
    answer = found ? found.index + ":" + [...found].map(show).join() : "null";
  } catch (error) {
    answer = error.name;
  }
  if (answer !== expected) {
    throw Error(`/${pattern}/${flags}: ${answer}, not ${expected}`);
  }
}
console.log("limits as listed");
