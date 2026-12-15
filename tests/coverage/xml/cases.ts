import type { JsonCase } from "../json/cases.ts";

function internal(declarations: string, root = "<r/>") {
  return `<!DOCTYPE r [${declarations}]>${root}`;
}

const valid: [string, string][] = [
  ["Names", internal("<!ATTLIST r a IDREFS #REQUIRED>", "<r a='foo  bar baz'/>")],
  ["Nmtoken", internal("<!ATTLIST r a (42|x-y|.z) #REQUIRED>", "<r a='42'/>")],
  ["Nmtokens", internal("<!ATTLIST r b NMTOKENS #IMPLIED>", "<r b='x-y  .z 42'/>")],
  [
    "EntityValue",
    internal("<!ENTITY greeting 'hello &amp; &#x77;orld'>", "<r>&greeting;</r>")
  ],
  ["SystemLiteral", internal(`<!NOTATION bin SYSTEM 'urn:data:binary'>`)],
  ["PubidLiteral", internal(`<!NOTATION text PUBLIC "-//Example//NOTATION TXT//EN">`)],
  ["PubidChar", internal(`<!NOTATION doc PUBLIC "A-Z 0-9'()+,./:=?;!*#@$_%">`)],
  ["DeclSep", internal(`<!ENTITY % space ' '> %space; <!ELEMENT r EMPTY>`)],
  ["elementdecl", internal("<!ELEMENT r ANY>", "<r><child/></r>")],
  ["contentspec", internal("<!ELEMENT r EMPTY>")],
  ["children", internal("<!ELEMENT r (item+,last?)>", "<r><item/></r>")],
  ["cp", internal("<!ELEMENT r ((a|b)?,c*)>", "<r><b/><c/></r>")],
  ["choice", internal("<!ELEMENT r (a|b|c)>", "<r><b/></r>")],
  ["seq", internal("<!ELEMENT r (a,b,c)>", "<r><a/><b/><c/></r>")],
  ["Mixed", internal("<!ELEMENT r (#PCDATA|i|b)*>", "<r>one<i>two</i>three</r>")],
  [
    "AttlistDecl",
    internal("<!ATTLIST r a CDATA #REQUIRED b ID #IMPLIED>", "<r a='one' b='two'/>")
  ],
  ["AttDef", internal("<!ATTLIST r a NMTOKEN #REQUIRED>", "<r a='a-b'/>")],
  ["AttType", internal("<!ATTLIST r a ID #REQUIRED>", "<r a='doc'/>")],
  ["StringType", internal("<!ATTLIST r a CDATA #IMPLIED>", "<r a='a   b'/>")],
  ["TokenizedType", internal("<!ATTLIST r a IDREF #IMPLIED>", "<r a='  item  '/>")],
  ["EnumeratedType", internal("<!ATTLIST r a (on|off) #REQUIRED>", "<r a='off'/>")],
  [
    "NotationType",
    internal(
      `<!NOTATION png SYSTEM 'urn:png'><!ATTLIST r a NOTATION (png) #IMPLIED>`,
      "<r a='png'/>"
    )
  ],
  ["Enumeration", internal("<!ATTLIST r b ( 1 | 2 | 3 ) #IMPLIED>", "<r b='2'/>")],
  ["DefaultDecl", internal(`<!ATTLIST r a CDATA #FIXED 'yes'>`, "<r a='yes'/>")],
  ["PEReference", internal(`<!ENTITY % def '<!ELEMENT r EMPTY>'>%def;`)],
  ["EntityDecl", internal(`<!ENTITY x 'alpha'>`, "<r a='&x;'/>")],
  ["GEDecl", internal(`<!ENTITY item '<i>child</i>'>`, "<r>&item;</r>")],
  ["PEDecl", internal(`<!ENTITY % extras SYSTEM 'urn:extras'>`)],
  ["EntityDef", internal(`<!ENTITY x 'left'><!ENTITY y '&x; right'>`, "<r>&y;</r>")],
  ["PEDef", internal(`<!ENTITY % comment '<!-- included -->'>%comment;`)],
  ["ExternalID", internal(`<!NOTATION txt PUBLIC '-//Example//EN' 'urn:text'>`)],
  [
    "NDataDecl",
    internal(
      `<!NOTATION png SYSTEM 'urn:png'><!ENTITY icon SYSTEM 'urn:icon' NDATA png>`
    )
  ],
  ["NotationDecl", internal(`<!NOTATION code SYSTEM 'urn:source'>`)],
  ["PublicID", internal(`<!NOTATION image PUBLIC 'image/png'>`)],
  ["Letter", "<Ωmega/>"],
  ["BaseChar", "<Жук/>"],
  ["Ideographic", "<漢字/>"],
  ["CombiningChar", "<é/>"],
  ["Digit", "<n٣/>"],
  ["Extender", "<a·b/>"],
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
  ["bad-choice", "choice", internal("<!ELEMENT r (a|)>")],
  ["mixed-separators", "seq", internal("<!ELEMENT r (a,b|c)>")],
  ["incomplete-mixed", "Mixed", internal("<!ELEMENT r (#PCDATA|b)>")],
  ["bad-enum", "Enumeration", internal("<!ATTLIST r a (a||b) #IMPLIED>")],
  ["bad-default", "DefaultDecl", internal("<!ATTLIST r a CDATA #FIXED>")],
  ["bad-public-char", "PubidChar", internal("<!NOTATION x PUBLIC 'a^b'>")],
  ["missing-ndata-name", "NDataDecl", internal("<!ENTITY x SYSTEM 'urn:x' NDATA>")],
  ["unfinished-entity", "EntityValue", internal("<!ENTITY x 'abc>")],
  ["bad-parameter-reference", "PEReference", internal("<!ENTITY % x ' '>%x")],
  ["leading-combining", "CombiningChar", "<́abc/>"],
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

// External subsets and parsed entities are standalone inputs. No resource
// resolution is necessary to exercise their grammar.
const external: [string, string, boolean][] = [
  ["extSubset", "<?xml version='1.0' encoding='UTF-8'?><!ELEMENT r EMPTY>", true],
  [
    "extSubsetDecl",
    "<!-- declarations --><!ELEMENT r ANY><!ATTLIST r a ID #IMPLIED>",
    true
  ],
  ["conditionalSect", "<![INCLUDE[<![IGNORE[unused]]>]]>", true],
  ["includeSect", "<![ INCLUDE [<!ELEMENT item (#PCDATA)>]]>", true],
  ["ignoreSect", "<![IGNORE[<!ELEMENT malformed >]]>", true],
  ["ignoreSectContents", "<![IGNORE[before <![ inner ]]> after]]>", true],
  ["Ignore", "<![IGNORE[< & ] and [[ are text]]>", true],
  ["TextDecl", "<?xml encoding='UTF-8'?>some text", true],
  ["extParsedEnt", "lead<a/>text<b/>tail", true],
  ["conditionalSect", "<![MAYBE[<!ELEMENT a EMPTY>]]>", false],
  ["includeSect", "<![INCLUDE[<!ELEMENT malformed >]]>", false],
  ["ignoreSectContents", "<![IGNORE[<![nested]]>", false],
  ["TextDecl", "<?xml version='1.0'?>text", false],
  ["extParsedEnt", "lead<a>text</b>", false]
];
export const cases: JsonCase[] = [
  ...external.map(([feature, text, accepted]) => ({
    id: `${accepted ? "valid" : "invalid"}-${feature}`,
    feature: `NT-${feature}`,
    input:
      (feature === "TextDecl" || feature === "extParsedEnt" ? "entity:" : "dtd:") +
      text,
    accepted
  })),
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
