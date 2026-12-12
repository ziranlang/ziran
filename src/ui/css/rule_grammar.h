#ifndef ZIRAN_CSS_RULE_GRAMMAR_H
#define ZIRAN_CSS_RULE_GRAMMAR_H

/* Descriptor names are local to a rule. An identically named declaration
 * in a different rule can have a completely different grammar. */
typedef struct {
  const char *owner, *names, *pattern;
} CssDescriptor;

static const CssDescriptor descriptor_rules[] = {
    {"color-profile", "components", "<ident>#"},
    {"color-profile", "rendering-intent",
     "relative-colorimetric|absolute-colorimetric|perceptual|saturation"},
    {"color-profile", "src", "<url>"},
    {"container", "fallback", "none|<try-tactics>|<area>|any"},
    {"container", "scrollable scrolled", "none|<edge>|<axis>"},
    {"container", "snapped", "none|<axis>|both"},
    {"container", "stuck", "none|<edge>"},
    {"counter-style", "additive-symbols", "<weighted-symbol>#"},
    {"counter-style", "fallback", "<counter-name>"},
    {"counter-style", "negative", "<symbol>{1,2}"},
    {"counter-style", "pad", "<weighted-symbol>"},
    {"counter-style", "prefix suffix", "<symbol>"},
    {"counter-style", "range", "auto;<counter-range>#"},
    {"counter-style", "speak-as",
     "auto|bullets|numbers|words|spell-out|<counter-name>"},
    {"counter-style", "symbols", "<symbol>+"},
    {"counter-style", "system", "<counter-system>"},
    {"environment-map", "format", "equirectangular|cube"},
    {"environment-map", "src", "<image>{1,6}"},
    {"font-face", "ascent-override descent-override line-gap-override",
     "<font-override>"},
    {"font-face font-feature-values", "font-display", "<font-display>"},
    {"font-face", "font-family", "<font-name>"},
    {"font-face", "font-feature-settings", "normal;<feature>#"},
    {"font-face", "font-language-override", "normal|<string>"},
    {"font-face", "font-named-instance", "auto|<string>"},
    {"font-face", "font-size", "auto;<number>{1,2}"},
    {"font-face", "font-style", "<font-style-range>"},
    {"font-face", "font-variation-settings", "normal;<font-variation>#"},
    {"font-face", "font-weight", "<font-weight-range>"},
    {"font-face", "font-width", "auto;<font-width>{1,2}"},
    {"font-face", "size-adjust", "<nonnegative-percent>"},
    {"font-face", "src", "<font-src>#"},
    {"font-face", "subscript-position-override superscript-position-override",
     "<position-override>"},
    {"font-face", "subscript-size-override superscript-size-override",
     "<size-override>"},
    {"font-face", "unicode-range", "<unicode-range>#"},
    {"font-palette-values", "base-palette", "light|dark|<natural>"},
    {"font-palette-values", "font-family", "<font-name>#"},
    {"font-palette-values", "override-colors", "<override-color>#"},
    {"page", "bleed", "auto|<length>"},
    {"page", "marks", "none;& crop cross"},
    {"page", "page-margin-safety", "none|clamp|add"},
    {"page", "page-orientation", "upright|rotate-left|rotate-right"},
    {"page", "size", "<page-size>"},
    {"view-transition", "navigation", "auto|none"},
    {"view-transition", "types", "none;<transition-name>+"},
    {NULL, NULL, NULL}};

/* Validate the prelude separately from the block, so declarations can be
 * streamed without fitting an entire stylesheet in the value token buffer. */
static const CssGrammar rule_preludes[] = {
    {"apply", "<dashed-ident>|<dashed-function>"},
    {"charset", "<string>"},
    {"color-profile", "<dashed-ident>|device-cmyk"},
    {"counter-style", "<counter-name>"},
    {"else", "<boolean-expr>?"},
    {"font-feature-values", "<font-name>#"},
    {"font-palette-values location position-try supports-condition", "<dashed-ident>"},
    {"import", "<url>|<string> <import-conditions>?"},
    {"mixin", "<ident>|<named-function>"},
    {"namespace", "<ident>? <string>|<url>"},
    {"navigation", "<navigation-condition>"},
    {"page", "<page-list>?"},
    {"when", "<boolean-expr>"},
    {"annotation character-variant historical-forms ornaments styleset stylistic swash "
     "top-left-corner top-left top-center top-right top-right-corner "
     "bottom-left-corner bottom-left bottom-center bottom-right bottom-right-corner "
     "left-top left-middle left-bottom right-top right-middle right-bottom "
     "contents environment-map font-face private starting-style view-transition",
     ""},
    {NULL, NULL}};
#endif
