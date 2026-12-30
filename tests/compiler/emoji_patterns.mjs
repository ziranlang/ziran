// The properties of strings that patterns with the v flag can name.
const all = {
  Basic_Emoji: /^\p{Basic_Emoji}$/v,
  Emoji_Keycap_Sequence: /^\p{Emoji_Keycap_Sequence}$/v,
  RGI_Emoji_Modifier_Sequence: /^\p{RGI_Emoji_Modifier_Sequence}$/v,
  RGI_Emoji_Flag_Sequence: /^\p{RGI_Emoji_Flag_Sequence}$/v,
  RGI_Emoji_Tag_Sequence: /^\p{RGI_Emoji_Tag_Sequence}$/v,
  RGI_Emoji_ZWJ_Sequence: /^\p{RGI_Emoji_ZWJ_Sequence}$/v,
  RGI_Emoji: /^\p{RGI_Emoji}$/v
};
const scotland = "\u{1f3f4}\u{e0067}\u{e0062}\u{e0073}\u{e0063}\u{e0074}\u{e007f}";
const samples = "😀,❤️,❤,7️⃣,7,👍🏽,👍,🇧🇷,🇧🇧🇧,🇧,👩🏽‍🚀,👩‍🚀,🧑🏻‍❤️‍🧑🏿,🧑🏻‍❤️‍🧑🏻,👩🏻‍❤️‍👩🏻,⛹️‍♀️,⛹‍♀️".split(",");
samples.push(scotland);
for (const [name, pattern] of Object.entries(all)) {
  const made = new RegExp(`^\\p{${name}}$`, "vi");
  console.log(
    name,
    samples.filter((s) => pattern.test(s)).join(" "),
    samples.every((s) => pattern.test(s) === made.test(s))
  );
}
const text = `a1️⃣b 👩🏽‍🚀🇧🇷${scotland}❤️7`;
console.log(text.match(/\p{RGI_Emoji}/gv).length);
console.log(text.match(/[\p{RGI_Emoji}--\p{Emoji_Keycap_Sequence}]/gv).length);
console.log(text.match(/[\p{RGI_Emoji}&&[\q{1️⃣|x}\d]]/gv).join());
console.log(text.replace(/(\p{RGI_Emoji})+(?<last>\p{Basic_Emoji})/v, "<$<last>>"));
for (const [source, flags] of [
  ["\\p{RGI_Emoji}", "u"],
  ["\\P{RGI_Emoji}", "v"],
  ["[^\\p{RGI_Emoji}]", "v"]
]) {
  try {
    console.log(source, flags, new RegExp(source, flags).test("x"));
  } catch (error) {
    console.log(source, flags, error.name);
  }
}
