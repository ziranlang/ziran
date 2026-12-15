import type { JsonCase } from "../json/cases.ts";

const valid: [string, string][] = [
  ["document", "<root/>"],
  ["Char", "<r>é日本語😀</r>"],
  ["S", "<r \t\n a = 'value'\r />"],
  ["NameStartChar", "<_root/>"],
  ["NameChar", "<root-1.ext/>"],
  ["Name", "<名前/>"],
  ["AttValue", "<r a=\"one &amp; two\" b='three &quot;four&quot;'/>"],
  ["CharData", "<r>one &lt; two &amp; three</r>"],
  ["Comment", "<!-- before --><r><!-- inside -->text</r>"],
  ["PI", "<?target one two?><r/>"],
  ["PITarget", "<?target-1 data?><r/>"],
  ["CDSect", "<r><![CDATA[a < b & c]]></r>"],
  ["CDStart", "<r><![CDATA[<]]></r>"],
  ["CData", "<r><![CDATA[]]></r>"],
  ["CDEnd", "<r><![CDATA[end]]></r>"],
  ["prolog", "<?xml version='1.0'?><!-- prolog --><?target data?><r/>"],
  ["XMLDecl", "<?xml version='1.0' encoding='UTF-8' standalone='yes'?><r/>"],
  ["VersionInfo", '<?xml version = "1.0"?><r/>'],
  ["Eq", "<r a = \"one\" b= 'two'/>"],
  ["VersionNum", "<?xml version='1.0'?><r/>"],
  ["Misc", "<!-- before --><r/>\n<?after data?><!-- after -->"],
  ["doctypedecl", "<!DOCTYPE r [<!ELEMENT r EMPTY>]><r/>"],
  [
    "intSubset",
    "<!DOCTYPE r [<!ELEMENT r EMPTY><!ATTLIST r a CDATA #IMPLIED>]><r a='v'/>"
  ],
  ["markupdecl", "<!DOCTYPE r [<!ELEMENT r (#PCDATA)>]><r>text</r>"],
  ["SDDecl", "<?xml version='1.0' standalone='no'?><r/>"],
  ["element", "<r><child>text</child><empty/></r>"],
  ["STag", "<root a='v'>text</root>"],
  ["Attribute", "<r a='one' b='two'/>"],
  ["ETag", "<root>text</root >"],
  ["content", "<r>a<child/>b<![CDATA[c]]><!-- comment -->d</r>"],
  ["EmptyElemTag", "<empty />"],
  ["CharRef", "<r>&#65;&#x41;&#x1F600;</r>"],
  ["Reference", "<r>&lt;&gt;&amp;&apos;&quot;</r>"],
  ["EntityRef", "<r>&amp;</r>"],
  ["EncodingDecl", "<?xml version='1.0' encoding='UTF-8'?><r/>"],
  ["EncName", "<?xml version='1.0' encoding='utf-8'?><r/>"]
];

const invalid: [string, string, string][] = [
  ["multiple-roots", "document", "<a/><b/>"],
  ["unclosed-root", "element", "<r>"],
  ["mismatched-end-tag", "ETag", "<r><a/></wrong>"],
  ["leading-digit-name", "NameStartChar", "<1root/>"],
  ["bad-name-character", "NameChar", "<ro?ot/>"],
  ["bad-xml-character", "Char", "<r>\u0001</r>"],
  ["unquoted-attribute", "AttValue", "<r a=value/>"],
  ["duplicate-attribute", "Attribute", "<r a='one' a='two'/>"],
  ["missing-attribute-equals", "Eq", "<r a 'v'/>"],
  ["raw-less-than-in-attribute", "AttValue", "<r a='<'/>"],
  ["raw-ampersand", "Reference", "<r>a & b</r>"],
  ["unknown-entity", "EntityRef", "<r>&missing;</r>"],
  ["zero-character-reference", "CharRef", "<r>&#0;</r>"],
  ["out-of-range-reference", "CharRef", "<r>&#x110000;</r>"],
  ["double-hyphen-comment", "Comment", "<!-- a--b --><r/>"],
  ["unclosed-cdata", "CDEnd", "<r><![CDATA[text</r>"],
  ["cdata-end-in-text", "CharData", "<r>one]]>two</r>"],
  ["reserved-pi-target", "PITarget", "<?XML data?><r/>"],
  ["bad-standalone", "SDDecl", "<?xml version='1.0' standalone='maybe'?><r/>"],
  ["xml-declaration-after-root", "XMLDecl", "<r/><?xml version='1.0'?>"]
];

export const cases: JsonCase[] = [
  ...valid.map(([feature, input]) => ({
    id: `valid-${feature}`,
    feature: `NT-${feature}`,
    input,
    accepted: true
  })),
  ...invalid.map(([id, feature, input]) => ({
    id,
    feature: `NT-${feature}`,
    input,
    accepted: false
  }))
];
