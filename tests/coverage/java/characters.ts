import type { Case } from "./cases.ts";
export const characters: Case[] = [];
const samples: Record<string, number[]> = {
  isAlphabetic: [0x5d0, 0x301],
  isDefined: [0x4e2d, 0x378],
  isDigit: [0x966, 0xa9],
  isIdentifierIgnorable: [0x200d, 0x5f],
  isIdeographic: [0x4e2d, 0x41],
  isJavaIdentifierPart: [0x301, 0x2f],
  isJavaIdentifierStart: [0x24, 0x30],
  isJavaLetter: [0x24, 0x31],
  isJavaLetterOrDigit: [0x30, 0x3a],
  isLetter: [0x3a9, 0x30],
  isLetterOrDigit: [0xff14, 0x40],
  isLowerCase: [0xe9, 0xc9],
  isMirrored: [0x28, 0x41],
  isTitleCase: [0x1c5, 0x1c4],
  isUnicodeIdentifierPart: [0x301, 0x24],
  isUnicodeIdentifierStart: [0x3a9, 0x24],
  isUpperCase: [0x3a3, 0x3c3],
  isEmoji: [0x1f600, 0x41],
  isEmojiComponent: [0x200d, 0x41],
  isEmojiModifier: [0x1f3fc, 0x1f400],
  isEmojiModifierBase: [0x1f44d, 0x1f3fc],
  isEmojiPresentation: [0x1f600, 0x23],
  isExtendedPictographic: [0x1f984, 0x31],
  getType: [0xd800, 0x3b1],
  getDirectionality: [0x5d0, 0x61],
  getNumericValue: [0x216b, 0xbd],
  digit: [0xff26, 0x39],
  toLowerCase: [0x3a3, 0x130],
  toUpperCase: [0xe9, 0xdf],
  toTitleCase: [0x1c6, 0x3c3]
};
for (const [method, points] of Object.entries(samples))
  for (const type of ["char", "int"]) {
    if (
      type === "char" &&
      [
        "isAlphabetic",
        "isIdeographic",
        "isEmoji",
        "isEmojiComponent",
        "isEmojiModifier",
        "isEmojiModifierBase",
        "isEmojiPresentation",
        "isExtendedPictographic"
      ].includes(method)
    )
      continue;
    if (type === "int" && ["isJavaLetter", "isJavaLetterOrDigit"].includes(method))
      continue;
    const api = `java.lang.Character.${method}(${type}${method === "digit" ? ",int" : ""})`;
    const codes =
      type === "int" ? [...points, 0x10428, 0x1f600, 0x10ffff, -1, 0x110000] : points;
    const checks = codes.map(
      (c) =>
        `${method.startsWith("to") ? "(int)" : ""}Character.${method}(${type === "char" ? "(char)" : ""}${c}${method === "digit" ? ",16" : ""})`
    );
    characters.push({
      api,
      id: "character-" + api,
      section: "",
      batch: true,
      expression: '""+' + checks.join('+"/"+')
    });
  }
