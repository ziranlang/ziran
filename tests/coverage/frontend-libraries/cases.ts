import { reference } from "../kotlin/oracle.ts";

export function kotlin(dir: string) {
  const text = {
    removePrefix: ['"ababc".removePrefix("ab")', '"cab".removePrefix("ab")'],
    removeSuffix: ['"ababc".removeSuffix("bc")', '"abc".removeSuffix("ab")'],
    substringBefore: ['"a::b::c".substringBefore("::")', '"abc".substringBefore("-")'],
    substringAfter: ['"a::b::c".substringAfter("::")', '"abc".substringAfter("-")'],
    substringBeforeLast: [
      '"a::b::c".substringBeforeLast("::")',
      '"abc".substringBeforeLast("-")'
    ],
    substringAfterLast: [
      '"a::b::c".substringAfterLast("::")',
      '"abc".substringAfterLast("-")'
    ],
    take: ['"abcdef".take(2)', '"abc".take(9)'],
    drop: ['"abcdef".drop(2)', '"abc".drop(9)'],
    takeLast: ['"abcdef".takeLast(2)', '"abc".takeLast(0)'],
    dropLast: ['"abcdef".dropLast(2)', '"abc".dropLast(9)'],
    trim: ['"  a b  ".trim()', '"   ".trim()']
  };
  return reference(
    dir,
    Object.entries(text).map(([name, expressions]) => [
      name,
      `kotlin.text.${name}`,
      expressions.map((expr) => `println(${expr})`).join("\n")
    ])
  ).map(({ rules, input, expected }) => ({ api: rules[0], input, expected }));
}

export function pascalscript() {
  // Hand-derived ASCII examples. Positions are one-based and an absent match is zero.
  const cases = {
    Copy: ["WriteLn(Copy(s, 2, 3)); WriteLn(Copy(s, 5, 9));", "ana\nna"],
    Pos: ["WriteLn(Pos('ana', s)); WriteLn(Pos('x', s));", "2\n0"],
    Delete: ["Delete(s, 2, 3); WriteLn(s); Delete(s, 2, 9); WriteLn(s);", "bna\nb"],
    Insert: [
      "Insert('X', s, 2); WriteLn(s); Insert('Y', s, 8); WriteLn(s);",
      "bXanana\nbXananaY"
    ],
    Length: ["WriteLn(Length(s)); WriteLn(Length(''));", "6\n0"],
    Trim: ["WriteLn(Trim('  a b  ')); WriteLn(Trim('   '));", "a b\n"],
    UpperCase: ["WriteLn(UpperCase('aB-9'));", "AB-9"],
    LowerCase: ["WriteLn(LowerCase('Ab-9'));", "ab-9"],
    StrToInt: ["WriteLn(StrToInt('-012') + 2);", "-10"],
    IntToStr: ["WriteLn('n=' + IntToStr(-12));", "n=-12"],
    StrToIntDef: [
      "WriteLn(StrToIntDef('12x', 7)); WriteLn(StrToIntDef('12', 7));",
      "7\n12"
    ]
  };
  return Object.entries(cases).map(([api, [body, output]]) => ({
    api,
    input: `var s: String;\nbegin\n s := 'banana';\n ${body}\nend.\n`,
    expected: output + "\n"
  }));
}
