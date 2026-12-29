#ifndef ZIRAN_CSS_GRAMMAR_H
#define ZIRAN_CSS_GRAMMAR_H

/* Grammar for specified values. Spaces concatenate slots, | separates choices
 * within a slot and ; separates entire sequences. & introduces an unordered
 * set of slots. ?, *, +, # and {m,n} are CSS repetition operators. Functions
 * and anonymous square-bracket blocks enclose a separate argument grammar. */
typedef struct {
  const char *names, *pattern;
} CssGrammar;

static const CssGrammar value_types[] = {
    {"<indent-flags>", "& hanging each-line"},
    {"<alpha>", "<number>|<percentage>"},
    {"<factor>", "<nonnegative>|<nonnegative-percent>"},
    {"<ratio>", "<nonnegative>;<nonnegative> / <nonnegative>"},
    {"<url>", "<url-token>|url(<resource>)|src(<resource>)"},
    {"<box>", "border-box|padding-box|content-box"},
    {"<paint-box>", "<box>|fill-box|stroke-box|view-box"},
    {"<shape-box>", "<box>|margin-box"},
    {"<geometry-box>", "<paint-box>|margin-box"},
    {"<horizontal>", "left|center|right|<length-percentage>"},
    {"<vertical>", "top|center|bottom|<length-percentage>"},
    {"<position>", "<horizontal>|<vertical>;<horizontal> <vertical>;top|bottom|center "
                   "left|right|center;left|right <length-percentage> top|bottom "
                   "<length-percentage>;top|bottom <length-percentage> left|right "
                   "<length-percentage>"},
    {"<at-position>", "at <position>"},
    {"<repeat>", "repeat-x|repeat-y;repeat|space|round|no-repeat{1,2}"},
    {"<bg-size>", "cover|contain;auto|<nonnegative-lp>{1,2}"},
    {"<blend>",
     "normal|multiply|screen|overlay|darken|lighten|color-dodge|color-burn|hard-light|"
     "soft-light|difference|exclusion|hue|saturation|color|luminosity"},
    {"<color>",
     "<base-color>|<system-color>|light-dark(<color-pair>)|device-cmyk(<cmyk>)|color-"
     "mix(<color-mix>)|color-layers(<layers>)|contrast-color(<contrast>)|alpha(<"
     "relative-alpha>)|ictcp(<channels>)|jzazbz(<channels>)|jzczhz(<polar-channels>)|"
     "random-item(<color-options>)|inherit(<inherited-color>)"},
    {"<system-color>",
     "accentcolor|accentcolortext|activetext|buttonborder|buttonface|buttontext|canvas|"
     "canvastext|field|fieldtext|graytext|highlight|highlighttext|linktext|mark|"
     "marktext|selecteditem|selecteditemtext|visitedtext|activeborder|activecaption|"
     "appworkspace|background|buttonhighlight|buttonshadow|captiontext|inactiveborder|"
     "inactivecaption|inactivecaptiontext|infobackground|infotext|menu|menutext|"
     "scrollbar|threeddarkshadow|threedface|threedhighlight|threedlightshadow|"
     "threedshadow|window|windowframe|windowtext"},
    {"<color-pair>", "<color> , <color>"},
    {"<color-options>", "<dashed-ident> , <color>#"},
    {"<inherited-color>", "<dashed-ident>;<dashed-ident> , <color>"},
    {"<channel>", "none|<alpha>"},
    {"<opacity>", "/ <channel>"},
    {"<relative-alpha>", "from <color> <opacity>?"},
    {"<channels>", "<channel>{3,3} <opacity>?"},
    {"<polar-channels>", "<channel>{2,2} none|<number>|<angle> <opacity>?"},
    {"<cmyk>",
     "<channel>{4,4} <opacity>?;<alpha> , <alpha> , <alpha> , <alpha> <legacy-alpha>?"},
    {"<legacy-alpha>", ", <alpha>"},
    {"<interpolation>", "in "
                        "srgb|srgb-linear|display-p3|a98-rgb|prophoto-rgb|rec2020|lab|"
                        "oklab|xyz|xyz-d50|xyz-d65;in hsl|hwb|lch|oklch <hue-method>?"},
    {"<hue-method>", "shorter|longer|increasing|decreasing hue"},
    {"<weighted-color>", "<color> <weight>?;<weight> <color>"},
    {"<color-mix>", "<interpolation> , <weighted-color> , <weighted-color>"},
    {"<layers>", "<blend> , <color>#;<color>#"},
    {"<contrast>", "<color> tbd-bg|tbd-fg? wcag2(<contrast-target>)?"},
    {"<contrast-target>", "aa|aaa large|normal?;<nonnegative>"},
    {"<stripe>", "<color> <nonnegative-lp>|<flex>?;<nonnegative-lp>|<flex> <color>"},
    {"<line-color>", "<color>|stripes(<stripe>#)"},
    {"<line-style>",
     "none|hidden|solid|dashed|dotted|double|groove|ridge|inset|outset"},
    {"<line-width>", "thin|medium|thick|<nonnegative-length>"},
    {"<line>", "& <line-width> <line-style> <line-color>"},
    {"<rule-inset>", "<length-percentage>|overlap-join|overlap"},
    {"<image>", "<url>|<gradient>|image(<image-args>)|image-set(<image-option>#)|-"
                "webkit-image-set(<image-option>#)|cross-"
                "fade(<fade-image>#)|element(<hash-id>)|paint(<paint-args>)|filter(<"
                "filtered-image>)|light-dark(<image-pair>)"},
    {"<image-pair>", "none|<image> , none|<image>"},
    {"<image-args>", "ltr|rtl? <string>|<url> <image-color>?;ltr|rtl? <color>"},
    {"<image-color>", ", <color>"},
    {"<image-option>", "<string>|<image> <resolution>? "
                       "type(<string>)?;<string>|<image> type(<string>) <resolution>"},
    {"<paint-args>", "<custom-ident>;<custom-ident> , <paint-value>#"},
    {"<paint-value>", "<color>|<length-percentage>|<string>|<number>|<custom-ident>"},
    {"<fade-image>", "<color>|<image> <weight>?;<weight> <color>|<image>"},
    {"<filtered-image>", "none|<image> , <filter>+"},
    {"<filter>",
     "<url>|blur(<nonnegative-length>?)|brightness(<factor>?)|contrast(<factor>?)|drop-"
     "shadow(<drop-shadow>)|grayscale(<factor>?)|hue-rotate(<rotation>?)|invert(<"
     "factor>?)|opacity(<factor>?)|saturate(<factor>?)|sepia(<factor>?)"},
    {"<shadow-offset>", "<length>{2,2} <nonnegative-length>?"},
    {"<drop-shadow>", "<color>? <shadow-offset>;<shadow-offset> <color>"},
    {"<mask-layer>", "& none|<image> <position-size> <repeat> <paint-box> no-clip "
                     "<composite> <mask-mode>"},
    {"<position-size>", "<position>;<position> / <bg-size>"},
    {"<composite>", "add|subtract|intersect|exclude"},
    {"<mask-mode>", "alpha|luminance|match-source"},
    {"<dynamic-range>",
     "standard|constrained-high|no-limit|dynamic-range-limit-mix(<range-item>#)"},
    {"<range-item>", "<dynamic-range> <weight>"},

    {"<transform>",
     "matrix(<matrix>)|matrix3d(<matrix3d>)|perspective(<perspective>)|rotate(<"
     "rotation>)|rotate3d(<rotate3d>)|rotateX(<rotation>)|rotateY(<rotation>)|rotateZ(<"
     "rotation>)|scale(<scale>)|scale3d(<scale3d>)|scaleX(<alpha>)|scaleY(<alpha>)|"
     "scaleZ(<alpha>)|skew(<skew>)|skewX(<rotation>)|skewY(<rotation>)|translate(<"
     "translate>)|translate3d(<translate3d>)|translateX(<length-percentage>)|"
     "translateY(<length-percentage>)|translateZ(<length>)|transform-mix(<transform-"
     "mix>)"},
    {"<matrix>", "<number> , <number> , <number> , <number> , <number> , <number>"},
    {"<row>", "<number> , <number> , <number> , <number>"},
    {"<matrix3d>", "<row> , <row> , <row> , <row>"},
    {"<perspective>", "none|<nonnegative-length>"},
    {"<rotate3d>", "<number> , <number> , <number> , <rotation>"},
    {"<scale>", "<alpha>;<alpha> , <alpha>"},
    {"<scale3d>", "<alpha> , <alpha> , <alpha>"},
    {"<skew>", "<rotation>;<rotation> , <rotation>"},
    {"<translate>", "<length-percentage>;<length-percentage> , <length-percentage>"},
    {"<translate3d>", "<length-percentage> , <length-percentage> , <length>"},
    {"<transform-mix>", "<transform>+ <weight>? , <transform>+ <weight>?"},

    {"<basic-shape>", "circle(<circle>)|ellipse(<ellipse>)|inset(<inset>)|rect(<rect>)|"
                      "xywh(<xywh>)|path(<path>)|polygon(<polygon>)|shape(<shape>)"},
    {"<radius>", "closest-side|farthest-side|<nonnegative-lp>"},
    {"<circle>", "<radius>? <at-position>?"},
    {"<ellipse>", "<radius>{2,2} <at-position>?;<at-position>?"},
    {"<round>",
     "round <nonnegative-lp>{1,4};round <nonnegative-lp>{1,4} / <nonnegative-lp>{1,4}"},
    {"<inset>", "<length-percentage>{1,4} <round>?"},
    {"<rect>", "auto|<length-percentage>{4,4} <round>?"},
    {"<xywh>", "<pair> <nonnegative-lp>{2,2} <round>?"},
    {"<clip-edge>", "auto|<length>"},
    {"<clip-rect>",
     "<clip-edge> , <clip-edge> , <clip-edge> , <clip-edge>;<clip-edge>{4,4}"},
    {"<fill-rule>", "nonzero|evenodd"},
    {"<path>", "<string>;<fill-rule> , <string>"},
    {"<pair>", "<length-percentage>{2,2}"},
    {"<polygon>", "<pair>#;<fill-rule> , <pair>#"},
    {"<shape>", "<fill-rule>? from <position> , <command>#"},
    {"<endpoint>", "to <position>;by <pair>"},
    {"<control>", "<position>;<pair> from start|end|origin"},
    {"<command>", "close;move|line <endpoint>;hline to <horizontal>;vline to "
                  "<vertical>;hline|vline by <length-percentage>;arc <endpoint> of "
                  "<nonnegative-lp>{1,2} <arc-options>?;curve <endpoint> with "
                  "<control> <second-control>?;smooth <endpoint> <smooth-control>?"},
    {"<second-control>", "/ <control>"},
    {"<smooth-control>", "with <control>"},
    {"<arc-options>", "& large|small cw|ccw <arc-rotation>"},
    {"<arc-rotation>", "rotate <angle>"},
    {"<ray>",
     "<angle> closest-side|closest-corner|farthest-side|farthest-corner|sides? "
     "contain? <at-position>?"},
    {"<offset-path>", "ray(<ray>)|<url>|<basic-shape>"},

    {"<counter-style>", "<custom-ident>|symbols(<symbols>)"},
    {"<symbols>", "cyclic|numeric|alphabetic|symbolic|fixed? <string>|<image>+"},
    {"<counter-arg>", "<counter-name> <style-arg>?"},
    {"<counters-arg>", "<counter-name> , <string> <style-arg>?"},
    {"<style-arg>", ", <counter-style>"},
    {"<increment>", "<counter-name> <integer>?"},
    {"<reset>", "<counter-name>|reversed(<counter-name>) <integer>?"},
    {"<counter>", "counter(<counter-arg>)|counters(<counters-arg>)"},
    {"<target>", "<url>|<string>|attr(<attr>)"},
    {"<target-count>", "<target> , <counter-arg>"},
    {"<target-counts>", "<target> , <counters-arg>"},
    {"<target-text>", "<target>;<target> , content|before|after|first-letter"},
    {"<named-string>", "<custom-ident>;<custom-ident> , first|start|last|first-except"},
    {"<content-item>",
     "<string>|<image>|<counter>|open-quote|close-quote|no-open-quote|no-close-quote|"
     "attr(<attr>)|leader(<leader>)|target-counter(<target-count>)|target-counters(<"
     "target-counts>)|target-text(<target-text>)|string(<named-string>)|content(<"
     "content-source>?)"},
    {"<content-source>", "text|before|after|first-letter"},
    {"<leader>", "dotted|solid|space|<string>"},
    {"<alt>", "/ <string>|<counter>|attr(<attr>)+"},
    {"<attr>", "<ident> <attr-type>? <attr-default>?"},
    {"<attr-type>", "raw-string|type(<type-syntax>)|<unit>"},
    {"<syntax>",
     "< "
     "length|length-percentage|number|integer|percentage|angle|time|frequency|"
     "resolution|color|image|custom-ident|string|transform-function|transform-list >"},
    {"<unit>", "%|px|em|rem|ch|ex|vh|vw|vmin|vmax|pt|pc|cm|mm|in|q|deg|grad|rad|turn|"
               "ms|s|hz|khz|dpi|dppx|dpcm"},
    {"<attr-default>",
     ", <string>|<color>|<number>|<length-percentage>|<time>|<angle>|<custom-ident>"},
    {"<env>", "<custom-ident> <natural>* <attr-default>?"},
    {"<anchor-side>", "inside|outside|top|right|bottom|left|start|end|self-start|self-"
                      "end|center|<percentage>"},
    {"<anchor>", "<dashed-ident>? <anchor-side> <length-default>?;<anchor-side> "
                 "<dashed-ident> <length-default>?"},
    {"<length-default>", ", <length-percentage>"},
    {"<anchor-size>",
     "<dashed-ident>? width|height|inline|block|self-inline|self-block? "
     "<length-default>?"},
    {"<inset-value>",
     "auto|<length-percentage>|anchor(<anchor>)|anchor-size(<anchor-size>)"},
    {"<try-order>", "normal|most-width|most-height|most-block-size|most-inline-size"},
    {"<try-tactics>", "& <dashed-ident> flip-block flip-inline flip-start"},
    {"<area>",
     "& left|right|span-left|span-right|x-start|x-end|span-x-start|span-x-end "
     "top|bottom|span-top|span-bottom|y-start|y-end|span-y-start|span-y-end "
     "center|span-all;& block-start|block-end|span-block-start|span-block-end "
     "inline-start|inline-end|span-inline-start|span-inline-end"},
    {"<try-list>", "none;<try-tactics>|<area>#"},
    {"<weighted-length>", "<length-percentage> <weight>?;<weight> <length-percentage>"},
    {"<calc-mix>", "<weighted-length> , <weighted-length>"},
    {"<calc-size>", "auto|any|min-content|max-content|fit-content|stretch|<length-"
                    "percentage> , <size-expression>"},
    {"<size-expression>",
     "size|<length-percentage>;size +|- <length-percentage>;size *|/ <number>"},
    {"<random-length>", "<length-percentage> , <length-percentage> <length-default>?"},
    {"<length-fn>",
     "anchor-size(<anchor-size>)|calc-mix(<calc-mix>)|calc-size(<calc-size>)|random(<"
     "random-length>)|attr(<attr>)|env(<env>)|if(<length-condition>)"},
    {"<length-condition>", "<length-branch> <further-branch>* <else-branch>?"},
    {"<length-branch>", "supports(<declaration>) : <length-percentage>"},
    {"<declaration>", "<ident> : <custom-ident>|<length-percentage>|<color>|<number>"},
    {"<further-branch>", "<semicolon> <length-branch>"},
    {"<else-branch>", "<semicolon> else : <length-percentage>"},
    {"<sibling>", "sibling-count()|sibling-index()"},
    {"<sibling-expression>", "<sibling>;<number> /|* <sibling>;<sibling> /|* <number>"},
    {"<axis>", "block|inline|x|y"},
    {"<timeline>", "<dashed-ident> <axis>?;<axis> <dashed-ident>"},
    {"<scroll>", "& nearest|root|self <axis>"},
    {"<view-inset>", "auto|<length-percentage>{1,2}"},
    {"<view>", "& <axis> <view-inset>"},
    {"<range-name>",
     "cover|contain|entry|exit|entry-crossing|exit-crossing|center|subject"},
    {"<range-end>", "normal|<length-percentage>;<range-name> <length-percentage>?"},
    {"<active-end>", "auto|<range-end>"},
    {"<range>", "<range-end>{1,2}"},
    {"<active-range>", "<active-end>{1,2}"},
    {"<trigger-range>", "<range>;<range> / <active-range>"},
    {"<event>", "change()|click()|dblclick()|focusin()|focusout()|input()|pointerdown()"
                "|pointerenter()|pointerleave()|pointerup()|keypress(<string>)"},
    {"<event-source>", "<event>;<event> / <event>"},
    {"<transition>", "<custom-ident> <duration> <time>? normal|allow-discrete"},
    {"<ident-args>", "<string>|<integer>|<ident>+"},
    {"<cursor>", "auto|default|none|context-menu|help|pointer|progress|wait|cell|"
                 "crosshair|text|vertical-text|alias|copy|move|no-drop|not-allowed|"
                 "grab|grabbing|e-resize|n-resize|ne-resize|nw-resize|s-resize|se-"
                 "resize|sw-resize|w-resize|ew-resize|ns-resize|nesw-resize|nwse-"
                 "resize|col-resize|row-resize|all-scroll|zoom-in|zoom-out"},
    {"<cursor-image>", "<url> ,;<url> <number>{2,2} ,"},
    {"<track>", "auto|min-content|max-content|<nonnegative-lp>|<flex>"},
    {"<line-names>", "(<line-name>*)"},
    {"<name-repeat>", "<positive>|auto-fill , <line-names>+"},
    {"<fixed-track>", "<line-names>? <nonnegative-lp>"},
    {"<auto-repeat>", "auto-fill|auto-fit , <fixed-track>+ <line-names>?"},
    {"<named-track>", "<line-names>? <track>"},
    {"<tracks>",
     "subgrid <line-names>|repeat(<name-repeat>)*;<fixed-track>* <line-names>? "
     "repeat(<auto-repeat>) <fixed-track>* <line-names>?;<named-track>+ <line-names>?"},
    {"<baseline>", "first|last? baseline"},
    {"<align>", "normal|stretch|space-around|space-between|space-evenly|<baseline>;"
                "safe|unsafe? start|end|center|flex-start|flex-end"},
    {"<justify>", "<align>;safe|unsafe? left|right"},
    {"<display-list>",
     "block|inline? flow|flow-root? list-item;list-item block|inline? flow|flow-root?"},
    {"<container-type>",
     "normal;size|inline-size scroll-state?;scroll-state size|inline-size?"},
    {"<container-names>", "none;<container-name>+"},
    {"<intrinsic>", "auto? none|<nonnegative-length>"},
    {"<clip-margin>", "& <box> <nonnegative-length>"},
    {"<break>", "auto|avoid|always|all|avoid-page|page|left|right|recto|verso|avoid-"
                "column|column|avoid-region|region"},
    {"<emphasis>", "& filled|open dot|circle|double-circle|triangle|sesame"},
    {"<wrap-style>", "auto|balance|stable|pretty|avoid-short-last|avoid-short-first"},
    {"<spacing>",
     "& trim-start|space-start trim-end|space-end trim-adjacent|space-adjacent"},
    {"<autospace>", "& ideograph-alpha ideograph-numeric punctuation insert|replace"},
    {"<font-width>",
     "ultra-condensed|extra-condensed|condensed|semi-condensed|normal|"
     "semi-expanded|expanded|extra-expanded|ultra-expanded|<nonnegative-percent>"},
    {"<feature>", "<tag> on|off|<natural>?"},
    {"<variation>", "<tag> <number>"},
    {"<font-variant>",
     "& small-caps <font-width> italic|oblique bold|bolder|lighter|<positive>"},
    {"<font-name>", "<string>;<custom-ident>+"},
    {"<generic>", "fangsong|kai|khmer-mul|nastaliq"},
    {"<alternate>",
     "& historical-forms stylistic(<custom-ident>) styleset(<custom-ident>#) "
     "character-variant(<custom-ident>#) swash(<custom-ident>) "
     "ornaments(<custom-ident>) annotation(<custom-ident>)"},
    {"<ligatures>",
     "& common-ligatures|no-common-ligatures "
     "discretionary-ligatures|no-discretionary-ligatures "
     "historical-ligatures|no-historical-ligatures contextual|no-contextual"},
    {"<east-asian>", "& jis78|jis83|jis90|jis04|simplified|traditional "
                     "full-width|proportional-width ruby"},
    {"<numeric>", "& lining-nums|oldstyle-nums proportional-nums|tabular-nums "
                  "diagonal-fractions|stacked-fractions ordinal slashed-zero"},
    {"<palette>", "normal|light|dark|<dashed-ident>|palette-mix(<palette-mix>)"},
    {"<palette-mix>", "<interpolation> , <palette> <weight>? , <palette> <weight>?"},
    {"<pause>", "<duration>|none|x-weak|weak|medium|strong|x-strong"},
    {"<voice>", "<generic-voice>;<font-name>"},
    {"<pitch>", "<semitones>;<frequency> absolute?;absolute "
                "<frequency>;x-low|low|medium|high|x-high "
                "<frequency>|<percentage>?;<percentage>"},
    {"<quote-pair>", "<string>{2,2}"},
    {"<paint>",
     "none|<color>|context-fill|context-stroke|<svg-paint>;<url> none|<color>?"},
    {"<dash>", "<nonnegative>|<nonnegative-lp>"},
    {"<slice>", "<factor>{1,4} fill?;fill <factor>{1,4}"},
    {"<repeat-edge>", "stretch|repeat|round|space{1,2}"},
    {"<snap-block>", "<length-percentage>;<length-percentage> , start|end|near"},
    {"<snap-inline>", "<length-percentage>;<length-percentage> , left|right|near"},
    {NULL, NULL}};
#endif
