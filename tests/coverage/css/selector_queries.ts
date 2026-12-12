import { condition } from "./queries.ts";

// CSS Conditional Rules 4 tests whether the entire complex selector is
// supported. This can probe states the native test tree cannot enter.
const simple = [
  "::after",
  "::before",
  "::checkmark",
  "::clear-icon",
  "::color-swatch",
  "::column",
  "::cue",
  "::cue-region",
  "::details-content",
  "::field-component",
  "::field-content",
  "::field-separator",
  "::file-selector-button",
  "::first-letter",
  "::first-line",
  "::grammar-error",
  "::interest-button",
  "::marker",
  "::picker-icon",
  "::placeholder",
  "::reveal-icon",
  "::scroll-marker",
  "::scroll-marker-group",
  "::search-text",
  "::selection",
  "::slider-fill",
  "::slider-thumb",
  "::slider-track",
  "::spelling-error",
  "::step-control",
  "::step-down",
  "::step-up",
  "::target-text",
  "::view-transition",
  ":active-view-transition",
  ":after",
  ":animated-image",
  ":any-link",
  ":autofill",
  ":before",
  ":blank",
  ":buffering",
  ":current",
  ":default",
  ":defined",
  ":first-letter",
  ":first-line",
  ":first-of-page",
  ":fullscreen",
  ":future",
  ":has-slotted",
  ":heading",
  ":high-value",
  ":host",
  ":in-range",
  ":interest-source",
  ":interest-target",
  ":invalid",
  ":last-of-page",
  ":link",
  ":local-link",
  ":low-value",
  ":modal",
  ":muted",
  ":navigation-source",
  ":open",
  ":optimal-value",
  ":optional",
  ":out-of-range",
  ":overscroll-closed",
  ":overscroll-open",
  ":past",
  ":paused",
  ":picture-in-picture",
  ":placeholder-shown",
  ":playing",
  ":popover-open",
  ":read-only",
  ":read-write",
  ":required",
  ":scope",
  ":seeking",
  ":snapped",
  ":snapped-block",
  ":snapped-inline",
  ":snapped-x",
  ":snapped-y",
  ":stalled",
  ":start-of-page",
  ":target",
  ":target-after",
  ":target-before",
  ":target-current",
  ":unchecked",
  ":user-invalid",
  ":user-valid",
  ":valid",
  ":visited",
  ":volume-locked",
  ":xr-overlay"
];

// The arguments are part of the support test. Leave @page-only selectors
// for page-rule tests, since selector() takes an element selector.
const argumentsByName: Record<string, [string, string]> = {
  "::cue": ["b", "#"],
  "::cue-region": ["#captions", "#"],
  "::highlight": ["search", "5"],
  "::part": ["tab active", "tab, active"],
  "::picker": ["select", "menu"],
  "::scroll-button": ["inline-end", "diagonal"],
  "::slotted": ["span.note", "span > em"],
  "::view-transition-group": ["panel", "3"],
  "::view-transition-group-children": ["*", "1px"],
  "::view-transition-image-pair": ["avatar", "a b"],
  "::view-transition-new": ["root", "a, b"],
  "::view-transition-old": ["photo", "#photo"],
  ":active-view-transition-type": ["forward", "123"],
  ":current": ["p", ">"],
  ":has": ["> .card", ":has(button)"],
  ":heading": ["2, 3", "2px"],
  ":host": [".compact", "div > p"],
  ":host-context": [".theme", "#"],
  ":matches": [".card, aside", "#"],
  ":nth-col": ["2n + 1", "n +"],
  ":nth-last-col": ["odd", "2.5"],
  ":nth-of-page": ["2", "2px"],
  ":state": ["expanded", "3"]
};

function selector(feature: string, valid: string, invalid: string) {
  return condition(feature, `selector(${valid})`, `selector(${invalid})`);
}

export const selectorQueries = [
  ...simple.map((name) => selector(`selectors/${name}`, name, `${name}(>)`)),
  ...Object.entries(argumentsByName).map(([name, [valid, invalid]]) =>
    selector(`selectors/${name}()`, `${name}(${valid})`, `${name}(${invalid})`)
  ),
  selector("selectors/||", "col.hot || td", "col.hot ||"),
  selector(
    "types/form-control-identifier for ::picker()",
    "select::picker(select)",
    "select::picker(42)"
  ),
  selector("types/highlight-name-selector", "p::highlight(*)", "p::highlight(a,b)"),
  selector(
    "types/scroll-button-direction",
    "nav::scroll-button(next)",
    "nav::scroll-button(sideways)"
  ),
  selector(
    "types/legacy-pseudo-element-selector",
    "p:first-letter",
    "p:first-letter()"
  ),
  selector("types/level", "article :heading(4)", "article :heading(4px)"),
  selector(
    "types/pt-name-selector",
    "::view-transition-new(*)",
    "::view-transition-new(1)"
  ),
  selector(
    "types/pt-class-selector",
    "::view-transition-old(.card.active)",
    "::view-transition-old(.card.)"
  ),
  selector(
    "types/pt-name-and-class-selector",
    "::view-transition-group(photo.large)",
    "::view-transition-group(photo..large)"
  ),
  selector("types/relative-real-selector", "li:has(+ li)", "li:has(+ ::after)"),
  selector(
    "types/relative-real-selector-list",
    "main:has(> div, + section)",
    "main:has(> div, +)"
  ),
  selector("types/ns-prefix", "*|a", "*||"),
  selector("types/wq-name", "[|title]", "[|]")
];
