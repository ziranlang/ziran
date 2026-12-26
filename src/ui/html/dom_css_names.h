/* The properties of CSS that a page can read: each longhand with its initial value, in
 * the order in which a computed style lists them, and the shorthands. */
static const char css_initial[] =
    "accent-color:auto;align-content:normal;align-items:normal;align-self:auto;"
    "alignment-baseline:auto;anchor-name:none;anchor-scope:none;"
    "animation-composition:replace;animation-delay:0s;animation-direction:normal;"
    "animation-duration:0s;animation-fill-mode:none;animation-iteration-count:1;"
    "animation-name:none;animation-play-state:running;animation-range-end:normal;"
    "animation-range-start:normal;animation-timeline:auto;"
    "animation-timing-function:ease;animation-trigger:none;app-region:none;"
    "appearance:none;aspect-ratio:auto;backdrop-filter:none;"
    "backface-visibility:visible;background-attachment:scroll;"
    "background-blend-mode:normal;background-clip:border-box;"
    "background-color:rgba(0, 0, 0, 0);background-image:none;"
    "background-origin:padding-box;background-position-x:0%;background-position-y:0%;"
    "background-repeat:repeat;background-size:auto;baseline-shift:0px;"
    "baseline-source:auto;block-size:auto;border-block-end-color:currentcolor;"
    "border-block-end-style:none;border-block-end-width:medium;"
    "border-block-start-color:currentcolor;border-block-start-style:none;"
    "border-block-start-width:medium;border-bottom-color:currentcolor;"
    "border-bottom-left-radius:0px;border-bottom-right-radius:0px;"
    "border-bottom-style:none;border-bottom-width:medium;border-collapse:separate;"
    "border-end-end-radius:0px;border-end-start-radius:0px;border-image-outset:0;"
    "border-image-repeat:stretch;border-image-slice:100%;border-image-source:none;"
    "border-image-width:1;border-inline-end-color:currentcolor;"
    "border-inline-end-style:none;border-inline-end-width:medium;"
    "border-inline-start-color:currentcolor;border-inline-start-style:none;"
    "border-inline-start-width:medium;border-left-color:currentcolor;"
    "border-left-style:none;border-left-width:medium;border-right-color:currentcolor;"
    "border-right-style:none;border-right-width:medium;border-shape:none;"
    "border-start-end-radius:0px;border-start-start-radius:0px;"
    "border-top-color:currentcolor;border-top-left-radius:0px;"
    "border-top-right-radius:0px;border-top-style:none;border-top-width:medium;"
    "bottom:auto;box-decoration-break:slice;box-shadow:none;box-sizing:content-box;"
    "break-after:auto;break-before:auto;break-inside:auto;buffered-rendering:auto;"
    "caption-side:top;caret-animation:auto;caret-color:currentcolor;caret-shape:auto;"
    "clear:none;clip:auto;clip-path:none;clip-rule:nonzero;color:black;"
    "color-interpolation:srgb;color-interpolation-filters:linearrgb;"
    "color-rendering:auto;color-scheme:normal;column-count:auto;column-fill:balance;"
    "column-gap:normal;column-height:auto;column-rule-break:normal;"
    "column-rule-color:currentcolor;column-rule-inset-cap-end:0px;"
    "column-rule-inset-cap-start:0px;column-rule-inset-junction-end:0px;"
    "column-rule-inset-junction-start:0px;column-rule-style:none;"
    "column-rule-visibility-items:normal;column-rule-width:medium;column-span:none;"
    "column-width:auto;column-wrap:auto;contain:none;"
    "contain-intrinsic-block-size:none;contain-intrinsic-height:none;"
    "contain-intrinsic-inline-size:none;contain-intrinsic-width:none;"
    "container-name:none;container-type:normal;content:normal;"
    "content-visibility:visible;corner-bottom-left-shape:superellipse(1);"
    "corner-bottom-right-shape:superellipse(1);corner-end-end-shape:superellipse(1);"
    "corner-end-start-shape:superellipse(1);corner-start-end-shape:superellipse(1);"
    "corner-start-start-shape:superellipse(1);corner-top-left-shape:superellipse(1);"
    "corner-top-right-shape:superellipse(1);counter-increment:none;"
    "counter-reset:none;counter-set:none;cursor:auto;cx:0px;cy:0px;d:none;"
    "direction:ltr;display:inline;dominant-baseline:auto;"
    "dynamic-range-limit:no-limit;empty-cells:show;field-sizing:fixed;"
    "fill:rgb(0, 0, 0);fill-opacity:1;fill-rule:nonzero;filter:none;flex-basis:auto;"
    "flex-direction:row;flex-grow:0;flex-line-count:1;flex-shrink:1;flex-wrap:nowrap;"
    "float:none;flood-color:rgb(0, 0, 0);flood-opacity:1;"
    "font-family:\"Times New Roman\";font-feature-settings:normal;font-kerning:auto;"
    "font-language-override:normal;font-optical-sizing:auto;font-palette:normal;"
    "font-size:16px;font-size-adjust:none;font-stretch:100%;font-style:normal;"
    "font-synthesis-small-caps:auto;font-synthesis-style:auto;"
    "font-synthesis-weight:auto;font-variant-alternates:normal;"
    "font-variant-caps:normal;font-variant-east-asian:normal;"
    "font-variant-emoji:normal;font-variant-ligatures:normal;"
    "font-variant-numeric:normal;font-variant-position:normal;"
    "font-variation-settings:normal;font-weight:400;forced-color-adjust:auto;"
    "frame-sizing:auto;grid-auto-columns:auto;grid-auto-flow:row;grid-auto-rows:auto;"
    "grid-column-end:auto;grid-column-start:auto;grid-row-end:auto;"
    "grid-row-start:auto;grid-template-areas:none;grid-template-columns:none;"
    "grid-template-rows:none;height:auto;hyphenate-character:auto;"
    "hyphenate-limit-chars:auto;hyphens:manual;image-orientation:from-image;"
    "image-rendering:auto;initial-letter:normal;inline-size:auto;"
    "inset-block-end:auto;inset-block-start:auto;inset-inline-end:auto;"
    "inset-inline-start:auto;interactivity:auto;interest-delay-end:normal;"
    "interest-delay-start:normal;interpolate-size:numeric-only;isolation:auto;"
    "justify-content:normal;justify-items:normal;justify-self:auto;left:auto;"
    "letter-spacing:normal;lighting-color:white;line-break:auto;line-height:normal;"
    "list-style-image:none;list-style-position:outside;list-style-type:disc;"
    "margin-block-end:0px;margin-block-start:0px;margin-bottom:0px;"
    "margin-inline-end:0px;margin-inline-start:0px;margin-left:0px;margin-right:0px;"
    "margin-top:0px;margin-trim:none;marker-end:none;marker-mid:none;"
    "marker-start:none;mask-clip:border-box;mask-composite:add;mask-image:none;"
    "mask-mode:match-source;mask-origin:border-box;mask-position:0% 0%;"
    "mask-repeat:repeat;mask-size:auto;mask-type:luminance;math-depth:0;"
    "math-shift:normal;math-style:normal;max-block-size:none;max-height:none;"
    "max-inline-size:none;max-width:none;min-block-size:auto;min-height:auto;"
    "min-inline-size:auto;min-width:auto;mix-blend-mode:normal;object-fit:fill;"
    "object-position:50% 50%;object-view-box:none;offset-anchor:auto;"
    "offset-distance:0px;offset-path:none;offset-position:normal;"
    "offset-rotate:auto 0deg;opacity:1;order:0;orphans:2;outline-color:currentcolor;"
    "outline-offset:0px;outline-style:none;outline-width:medium;overflow-anchor:auto;"
    "overflow-block:visible;overflow-clip-margin:0px;overflow-inline:visible;"
    "overflow-wrap:normal;overflow-x:visible;overflow-y:visible;overlay:none;"
    "overscroll-behavior-block:auto;overscroll-behavior-inline:auto;"
    "overscroll-behavior-x:auto;overscroll-behavior-y:auto;padding-block-end:0px;"
    "padding-block-start:0px;padding-bottom:0px;padding-inline-end:0px;"
    "padding-inline-start:0px;padding-left:0px;padding-right:0px;padding-top:0px;"
    "paint-order:normal;perspective:none;perspective-origin:50% 50%;"
    "pointer-events:auto;position:static;position-anchor:normal;position-area:none;"
    "position-try-fallbacks:none;position-try-order:normal;"
    "position-visibility:anchors-visible;print-color-adjust:economy;quotes:auto;"
    "r:0px;reading-flow:normal;reading-order:0;resize:none;right:auto;rotate:none;"
    "row-gap:normal;row-rule-break:normal;row-rule-color:currentcolor;"
    "row-rule-inset-cap-end:0px;row-rule-inset-cap-start:0px;"
    "row-rule-inset-junction-end:0px;row-rule-inset-junction-start:0px;"
    "row-rule-style:none;row-rule-visibility-items:normal;row-rule-width:medium;"
    "ruby-align:space-around;ruby-overhang:auto;ruby-position:over;"
    "rule-overlap:row-over-column;rx:auto;ry:auto;scale:none;scroll-axis-lock:auto;"
    "scroll-behavior:auto;scroll-initial-target:none;scroll-margin-block-end:0px;"
    "scroll-margin-block-start:0px;scroll-margin-bottom:0px;"
    "scroll-margin-inline-end:0px;scroll-margin-inline-start:0px;"
    "scroll-margin-left:0px;scroll-margin-right:0px;scroll-margin-top:0px;"
    "scroll-marker-group:none;scroll-padding-block-end:auto;"
    "scroll-padding-block-start:auto;scroll-padding-bottom:auto;"
    "scroll-padding-inline-end:auto;scroll-padding-inline-start:auto;"
    "scroll-padding-left:auto;scroll-padding-right:auto;scroll-padding-top:auto;"
    "scroll-snap-align:none;scroll-snap-stop:normal;scroll-snap-type:none;"
    "scroll-target-group:none;scroll-timeline-axis:block;scroll-timeline-name:none;"
    "scrollbar-color:auto;scrollbar-gutter:auto;scrollbar-width:auto;"
    "shape-image-threshold:0;shape-margin:0px;shape-outside:none;"
    "shape-rendering:auto;speak:normal;stop-color:rgb(0, 0, 0);stop-opacity:1;"
    "stroke:none;stroke-dasharray:none;stroke-dashoffset:0px;stroke-linecap:butt;"
    "stroke-linejoin:miter;stroke-miterlimit:4;stroke-opacity:1;stroke-width:1px;"
    "tab-size:8;table-layout:auto;text-align:start;text-align-last:auto;"
    "text-anchor:start;text-autospace:no-autospace;text-box-edge:auto;"
    "text-box-trim:none;text-combine-upright:none;text-decoration-color:currentcolor;"
    "text-decoration-line:none;text-decoration-skip-ink:auto;"
    "text-decoration-style:solid;text-decoration-thickness:auto;"
    "text-emphasis-color:currentcolor;text-emphasis-position:over;"
    "text-emphasis-style:none;text-fit:none;text-indent:0px;text-justify:auto;"
    "text-orientation:mixed;text-overflow:clip;text-rendering:auto;text-shadow:none;"
    "text-size-adjust:auto;text-spacing-trim:normal;text-transform:none;"
    "text-underline-offset:auto;text-underline-position:auto;text-wrap-mode:wrap;"
    "text-wrap-style:auto;timeline-scope:none;"
    "timeline-trigger-activation-range-end:normal;"
    "timeline-trigger-activation-range-start:normal;"
    "timeline-trigger-active-range-end:auto;timeline-trigger-active-range-start:auto;"
    "timeline-trigger-name:none;timeline-trigger-source:auto;top:auto;"
    "touch-action:auto;transform:none;transform-box:view-box;"
    "transform-origin:50% 50%;transform-style:flat;transition-behavior:normal;"
    "transition-delay:0s;transition-duration:0s;transition-property:all;"
    "transition-timing-function:ease;translate:none;trigger-scope:none;"
    "unicode-bidi:normal;user-select:auto;vector-effect:none;vertical-align:baseline;"
    "view-timeline-axis:block;view-timeline-inset:auto;view-timeline-name:none;"
    "view-transition-class:none;view-transition-group:normal;"
    "view-transition-name:none;view-transition-scope:none;visibility:visible;"
    "white-space-collapse:collapse;widows:2;width:auto;will-change:auto;"
    "window-drag:none;word-break:normal;word-spacing:normal;"
    "writing-mode:horizontal-tb;x:0px;y:0px;z-index:auto;zoom:1;"
    "-webkit-box-orient:horizontal;-webkit-font-smoothing:auto;"
    "-webkit-line-clamp:none;-webkit-tap-highlight-color:rgba(0, 0, 0, 0.18);"
    "-webkit-text-fill-color:currentcolor;-webkit-text-security:none;"
    "-webkit-text-stroke-color:currentcolor;-webkit-text-stroke-width:0px;"
    "-webkit-user-drag:auto;"
    "-webkit-border-horizontal-spacing:0px;-webkit-border-image:none;"
    "-webkit-border-vertical-spacing:0px;-webkit-box-align:stretch;"
    "-webkit-box-decoration-break:slice;-webkit-box-direction:normal;"
    "-webkit-box-flex:0;-webkit-box-ordinal-group:1;-webkit-box-pack:start;"
    "-webkit-box-reflect:none;-webkit-line-break:auto;-webkit-locale:auto;"
    "-webkit-mask-box-image:none;-webkit-mask-box-image-outset:0;"
    "-webkit-mask-box-image-repeat:stretch;-webkit-mask-box-image-slice:0 fill;"
    "-webkit-mask-box-image-source:none;-webkit-mask-box-image-width:auto;"
    "-webkit-mask-position-x:0%;-webkit-mask-position-y:0%;"
    "-webkit-rtl-ordering:logical;-webkit-ruby-position:before;"
    "-webkit-text-combine:none;-webkit-text-decorations-in-effect:none;"
    "-webkit-text-orientation:vertical-right;-webkit-user-modify:read-only;"
    "-webkit-writing-mode:horizontal-tb;";

/* How a shorthand puts its longhands together. */
typedef enum {
  SHORT_SIDES,  /* one to four values for top, right, bottom and left */
  SHORT_PAIR,   /* one or two */
  SHORT_ANY,    /* in any order */
  SHORT_LAYERS, /* in any order, for each entry of a list */
  SHORT_LINES,  /* grid lines with a slash between them */
  SHORT_BORDER,
  SHORT_BORDER_IMAGE,
  SHORT_RADIUS,
  SHORT_FLEX,
  SHORT_BACKGROUND,
  SHORT_POSITION,
  SHORT_FONT,
  SHORT_GROUP,
  SHORT_BREAK,
  SHORT_SPACE
} ShorthandKind;

typedef struct {
  const char *name, *parts;
  ShorthandKind kind;
} Shorthand;

/* A shorthand that holds others comes before them. */
static const Shorthand shorthands[] = {
    {"border",
     "border-top-width border-right-width border-bottom-width "
     "border-left-width border-top-style border-right-style "
     "border-bottom-style border-left-style border-top-color "
     "border-right-color border-bottom-color border-left-color "
     "border-image-source border-image-slice border-image-width "
     "border-image-outset border-image-repeat",
     SHORT_BORDER},
    {"border-width",
     "border-top-width border-right-width border-bottom-width "
     "border-left-width",
     SHORT_SIDES},
    {"border-style",
     "border-top-style border-right-style border-bottom-style "
     "border-left-style",
     SHORT_SIDES},
    {"border-color",
     "border-top-color border-right-color border-bottom-color "
     "border-left-color",
     SHORT_SIDES},
    {"border-image",
     "border-image-source border-image-slice border-image-width "
     "border-image-outset border-image-repeat",
     SHORT_BORDER_IMAGE},
    {"border-top", "border-top-width border-top-style border-top-color", SHORT_ANY},
    {"border-right", "border-right-width border-right-style border-right-color",
     SHORT_ANY},
    {"border-bottom", "border-bottom-width border-bottom-style border-bottom-color",
     SHORT_ANY},
    {"border-left", "border-left-width border-left-style border-left-color", SHORT_ANY},
    {"border-radius",
     "border-top-left-radius border-top-right-radius "
     "border-bottom-right-radius border-bottom-left-radius",
     SHORT_RADIUS},
    {"margin", "margin-top margin-right margin-bottom margin-left", SHORT_SIDES},
    {"padding", "padding-top padding-right padding-bottom padding-left", SHORT_SIDES},
    {"inset", "top right bottom left", SHORT_SIDES},
    {"scroll-margin",
     "scroll-margin-top scroll-margin-right scroll-margin-bottom "
     "scroll-margin-left",
     SHORT_SIDES},
    {"scroll-padding",
     "scroll-padding-top scroll-padding-right scroll-padding-bottom "
     "scroll-padding-left",
     SHORT_SIDES},
    {"overflow", "overflow-x overflow-y", SHORT_PAIR},
    {"gap", "row-gap column-gap", SHORT_PAIR},
    {"overscroll-behavior", "overscroll-behavior-x overscroll-behavior-y", SHORT_PAIR},
    {"place-content", "align-content justify-content", SHORT_PAIR},
    {"place-items", "align-items justify-items", SHORT_PAIR},
    {"place-self", "align-self justify-self", SHORT_PAIR},
    {"margin-block", "margin-block-start margin-block-end", SHORT_PAIR},
    {"margin-inline", "margin-inline-start margin-inline-end", SHORT_PAIR},
    {"padding-block", "padding-block-start padding-block-end", SHORT_PAIR},
    {"padding-inline", "padding-inline-start padding-inline-end", SHORT_PAIR},
    {"inset-block", "inset-block-start inset-block-end", SHORT_PAIR},
    {"inset-inline", "inset-inline-start inset-inline-end", SHORT_PAIR},
    {"border-block",
     "border-block-start-width border-block-end-width border-block-start-style "
     "border-block-end-style border-block-start-color border-block-end-color",
     SHORT_BORDER},
    {"border-inline",
     "border-inline-start-width border-inline-end-width border-inline-start-style "
     "border-inline-end-style border-inline-start-color border-inline-end-color",
     SHORT_BORDER},
    {"border-block-width", "border-block-start-width border-block-end-width",
     SHORT_PAIR},
    {"border-block-style", "border-block-start-style border-block-end-style",
     SHORT_PAIR},
    {"border-block-color", "border-block-start-color border-block-end-color",
     SHORT_PAIR},
    {"border-inline-width", "border-inline-start-width border-inline-end-width",
     SHORT_PAIR},
    {"border-inline-style", "border-inline-start-style border-inline-end-style",
     SHORT_PAIR},
    {"border-inline-color", "border-inline-start-color border-inline-end-color",
     SHORT_PAIR},
    {"border-block-start",
     "border-block-start-width border-block-start-style "
     "border-block-start-color",
     SHORT_ANY},
    {"border-block-end",
     "border-block-end-width border-block-end-style border-block-end-color", SHORT_ANY},
    {"border-inline-start",
     "border-inline-start-width border-inline-start-style "
     "border-inline-start-color",
     SHORT_ANY},
    {"border-inline-end",
     "border-inline-end-width border-inline-end-style border-inline-end-color",
     SHORT_ANY},
    {"font-variant",
     "font-variant-ligatures font-variant-caps font-variant-numeric "
     "font-variant-east-asian font-variant-alternates font-variant-position "
     "font-variant-emoji",
     SHORT_ANY},
    {"flex", "flex-grow flex-shrink flex-basis", SHORT_FLEX},
    {"flex-flow", "flex-direction flex-wrap", SHORT_ANY},
    {"outline", "outline-color outline-style outline-width", SHORT_ANY},
    {"list-style", "list-style-position list-style-image list-style-type", SHORT_ANY},
    {"text-decoration",
     "text-decoration-line text-decoration-thickness text-decoration-style "
     "text-decoration-color",
     SHORT_ANY},
    {"column-rule", "column-rule-width column-rule-style column-rule-color", SHORT_ANY},
    {"columns", "column-width column-count column-height column-wrap", SHORT_ANY},
    {"transition",
     "transition-behavior transition-duration transition-timing-function "
     "transition-delay transition-property",
     SHORT_LAYERS},
    {"animation",
     "animation-duration animation-timing-function animation-delay "
     "animation-iteration-count animation-direction animation-fill-mode "
     "animation-play-state animation-name animation-timeline "
     "animation-range-start animation-range-end",
     SHORT_LAYERS},
    {"background",
     "background-image background-position-x background-position-y "
     "background-size background-repeat background-attachment "
     "background-origin background-clip background-color",
     SHORT_BACKGROUND},
    {"background-position", "background-position-x background-position-y",
     SHORT_POSITION},
    {"font",
     "font-style font-variant-ligatures font-variant-caps "
     "font-variant-numeric font-variant-east-asian font-variant-alternates "
     "font-variant-position font-variant-emoji font-weight font-stretch "
     "font-size line-height font-family font-optical-sizing font-size-adjust "
     "font-kerning font-feature-settings font-variation-settings "
     "font-language-override",
     SHORT_FONT},
    {"grid-area", "grid-row-start grid-column-start grid-row-end grid-column-end",
     SHORT_LINES},
    {"grid-row", "grid-row-start grid-row-end", SHORT_LINES},
    {"grid-column", "grid-column-start grid-column-end", SHORT_LINES},
    {"border-spacing",
     "-webkit-border-horizontal-spacing -webkit-border-vertical-spacing", SHORT_PAIR},
    {"animation-range", "animation-range-start animation-range-end", SHORT_GROUP},
    {"container", "container-name container-type", SHORT_GROUP},
    {"contain-intrinsic-size", "contain-intrinsic-width contain-intrinsic-height",
     SHORT_PAIR},
    {"font-synthesis",
     "font-synthesis-weight font-synthesis-style font-synthesis-small-caps",
     SHORT_GROUP},
    {"grid",
     "grid-template-rows grid-template-columns grid-template-areas grid-auto-flow "
     "grid-auto-rows grid-auto-columns",
     SHORT_GROUP},
    {"grid-template", "grid-template-rows grid-template-columns grid-template-areas",
     SHORT_GROUP},
    {"marker", "marker-start marker-mid marker-end", SHORT_GROUP},
    {"mask",
     "mask-image -webkit-mask-position-x -webkit-mask-position-y mask-size mask-repeat "
     "mask-origin mask-clip mask-composite mask-mode",
     SHORT_GROUP},
    {"mask-position", "-webkit-mask-position-x -webkit-mask-position-y",
     SHORT_POSITION},
    {"-webkit-mask-box-image",
     "-webkit-mask-box-image-source -webkit-mask-box-image-slice "
     "-webkit-mask-box-image-width -webkit-mask-box-image-outset "
     "-webkit-mask-box-image-repeat",
     SHORT_BORDER_IMAGE},
    {"offset",
     "offset-position offset-path offset-distance offset-rotate offset-anchor",
     SHORT_GROUP},
    {"page-break-before", "break-before", SHORT_BREAK},
    {"page-break-after", "break-after", SHORT_BREAK},
    {"page-break-inside", "break-inside", SHORT_BREAK},
    {"position-try", "position-try-order position-try-fallbacks", SHORT_GROUP},
    {"scroll-margin-block", "scroll-margin-block-start scroll-margin-block-end",
     SHORT_PAIR},
    {"scroll-margin-inline", "scroll-margin-inline-start scroll-margin-inline-end",
     SHORT_PAIR},
    {"scroll-padding-block", "scroll-padding-block-start scroll-padding-block-end",
     SHORT_PAIR},
    {"scroll-padding-inline", "scroll-padding-inline-start scroll-padding-inline-end",
     SHORT_PAIR},
    {"scroll-timeline", "scroll-timeline-name scroll-timeline-axis", SHORT_GROUP},
    {"text-box", "text-box-trim text-box-edge", SHORT_GROUP},
    {"text-emphasis", "text-emphasis-style text-emphasis-color", SHORT_ANY},
    {"text-wrap", "text-wrap-mode text-wrap-style", SHORT_ANY},
    {"view-timeline", "view-timeline-name view-timeline-axis view-timeline-inset",
     SHORT_GROUP},
    {"-webkit-text-stroke", "-webkit-text-stroke-width -webkit-text-stroke-color",
     SHORT_ANY},
    {"white-space", "white-space-collapse text-wrap-mode", SHORT_SPACE}};
