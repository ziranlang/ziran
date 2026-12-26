import fs from "node:fs";
import type { Case } from "./cases.ts";

export const descriptors: Case[] = [];

function observe(api: string, expression: string) {
  descriptors.push({
    id: `descriptor-${api}`,
    section: "",
    batch: true,
    api,
    expression
  });
}

// Test state through the Java APIs. The manifest only identifies fields and
// families. In particular it carries no names, flags, dimensions or RGB data.
const observations: Record<string, string[]> = {
  TextKey: ["toString()"],
  Composite: ["getRule()"],
  Flavor: ["getMediaType()", "getMediaSubtype()", "getRepresentationClassName()"],
  Locale: ["getLanguage()", "getCountry()"],
  ClassDesc: ["descriptorString()", "isPrimitive()", "isArray()"],
  Level: ["getName()", "intValue()"],
  Label: ["toString()"],
  Accessible: [
    "toDisplayString(java.util.Locale.ENGLISH)",
    "toDisplayString(java.util.Locale.FRENCH)"
  ],
  BoxBoolean: ["booleanValue()"],
  BoxFloat: ["floatValue()*10000"],
  BoxInt: ["intValue()"],
  DigestName: ["getDigestAlgorithm()"],
  SystemColor: ["toString()"],
  SocketOption: ["name()"],
  SimpleType: ["getClassName()", "getTypeName()", "getDescription()"],
  QName: ["getNamespaceURI()", "getLocalPart()", "getPrefix()"],
  Block: ["toString()"],
  Attribute: ["toString()"],
  Color: ["getRGB()"],
  CSS: ["toString()", "isInherited()", "getDefaultValue()"],
  Operator: ["name()", "operatorName()", "arity()", "isAssociative()", "isBoolean()"],
  Page: ["toString()", "hashCode()"],
  PrintEnum: ["getValue()"],
  PrintSize: ["getX(1)", "getY(1)"],
  Region: ["getName()", "isSubregion()"],
  Tag: ["toString()", "isBlock()", "breaksFlow()", "isPreformatted()"]
};
for (const line of fs
  .readFileSync(new URL("./descriptors.tsv", import.meta.url), "utf8")
  .trimEnd()
  .split("\n")) {
  const [kind, field] = line.split("\t");
  observe(
    field,
    observations[kind]
      .map((call) =>
        kind === "BoxFloat"
          ? `(int)(${field}.${call})`
          : `${kind === "PrintSize" ? "(int)" : ""}${field}.${call}`
      )
      .join('+"/"+')
  );
}

function methods(owner: string, value: string, calls: string[]) {
  for (const call of calls) {
    observe(`${owner}.${call}`, `${value}.${call}`);
  }
}

const html = "javax.swing.text.html.HTML";
const css = "javax.swing.text.html.CSS.Attribute";
const region = "javax.swing.plaf.synth.Region";
const paper = "javax.print.attribute.standard.MediaSize.ISO.A4";
const sizeName = "javax.print.attribute.standard.MediaSizeName.ISO_A4";
const op = "jdk.incubator.vector.VectorOperators";
const block = "java.lang.Character.UnicodeBlock";
methods("java.lang.Character.Subset", `${block}.BASIC_LATIN`, ["toString()"]);
observe(
  "java.lang.Character.Subset.equals(java.lang.Object)",
  `${block}.BASIC_LATIN.equals(${block}.GREEK)`
);
methods(`${html}.Tag`, `${html}.Tag.PRE`, [
  "isBlock()",
  "breaksFlow()",
  "isPreformatted()",
  "toString()"
]);
methods(`${html}.Attribute`, `${html}.Attribute.HREF`, ["toString()"]);
methods(css, `${css}.COLOR`, ["getDefaultValue()", "isInherited()", "toString()"]);
methods(region, `${region}.SCROLL_BAR_THUMB`, [
  "getName()",
  "isSubregion()",
  "toString()"
]);
methods(`${op}.Operator`, `${op}.ADD`, [
  "name()",
  "operatorName()",
  "arity()",
  "isAssociative()",
  "isBoolean()"
]);
methods("javax.print.attribute.EnumSyntax", sizeName, ["getValue()", "hashCode()"]);
observe("javax.print.attribute.EnumSyntax.clone()", `${sizeName}.clone()==${sizeName}`);
for (const axis of ["X", "Y"]) {
  observe(
    `javax.print.attribute.Size2DSyntax.get${axis}(int)`,
    `(int)${paper}.get${axis}(1000)`
  );
}
methods("java.awt.Color", "java.awt.Color.ORANGE", [
  "getAlpha()",
  "getRed()",
  "getGreen()",
  "getBlue()",
  "getRGB()",
  "getTransparency()",
  "hashCode()",
  "toString()"
]);
observe(
  "java.awt.Color.equals(java.lang.Object)",
  "java.awt.Color.orange.equals(java.awt.Color.ORANGE) && !java.awt.Color.orange.equals(java.awt.Color.BLUE)"
);

methods("java.awt.AlphaComposite", "java.awt.AlphaComposite.SrcOver", ["getRule()"]);
methods("java.lang.constant.ClassDesc", "java.lang.constant.ConstantDescs.CD_int", [
  "descriptorString()",
  "isPrimitive()",
  "isArray()",
  "isClassOrInterface()"
]);
methods("java.net.SocketOption", "java.net.StandardSocketOptions.TCP_NODELAY", [
  "name()"
]);
methods(
  "java.text.AttributedCharacterIterator.Attribute",
  "java.text.DateFormat.Field.YEAR",
  ["toString()"]
);
methods("java.util.jar.Attributes.Name", "java.util.jar.Attributes.Name.MAIN_CLASS", [
  "toString()"
]);
methods("java.util.logging.Level", "java.util.logging.Level.WARNING", [
  "getName()",
  "intValue()",
  "hashCode()",
  "toString()"
]);
methods("java.util.Locale", "java.util.Locale.CANADA_FRENCH", [
  "getLanguage()",
  "getCountry()",
  "toString()",
  "toLanguageTag()"
]);
methods(
  "javax.management.openmbean.OpenType",
  "javax.management.openmbean.SimpleType.BIGINTEGER",
  ["getClassName()", "getTypeName()", "getDescription()", "isArray()"]
);
methods(
  "javax.print.DocFlavor",
  "javax.print.DocFlavor.INPUT_STREAM.TEXT_PLAIN_UTF_8",
  ["getMediaType()", "getMediaSubtype()", "getRepresentationClassName()"]
);
methods("javax.xml.namespace.QName", "javax.xml.datatype.DatatypeConstants.DATETIME", [
  "getNamespaceURI()",
  "getLocalPart()",
  "getPrefix()",
  "toString()"
]);
methods(
  "javax.sound.sampled.Control.Type",
  "javax.sound.sampled.FloatControl.Type.MASTER_GAIN",
  ["toString()"]
);

observe(
  "javax.accessibility.AccessibleBundle.toDisplayString(java.util.Locale)",
  "javax.accessibility.AccessibleRole.PUSH_BUTTON.toDisplayString(java.util.Locale.FRANCE)"
);
methods(
  "javax.swing.text.StyleConstants",
  "javax.swing.text.StyleConstants.FontFamily",
  ["toString()"]
);
methods("java.awt.SystemColor", "java.awt.SystemColor.textHighlight", ["toString()"]);
methods(
  "java.security.spec.MGF1ParameterSpec",
  "java.security.spec.MGF1ParameterSpec.SHA256",
  ["getDigestAlgorithm()"]
);
