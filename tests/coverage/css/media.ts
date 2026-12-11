// Native computed-style evidence for Media Queries Level 4.
// https://drafts.csswg.org/mediaqueries-4/
export const cases = [
  [
    "media-screen",
    "types/media-type",
    ".card{width:10px}@media screen{.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-print",
    "types/media-type",
    ".card{width:10px}@media print{.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-only",
    "types/media-query",
    ".card{width:10px}@media only screen and (width > 600px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-negated-type",
    "types/media-query",
    ".card{width:10px}@media not print and (width > 600px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-query-list",
    "types/media-query-list",
    ".card{width:10px}@media print, (width < 500px), screen{.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-invalid-list-member",
    "types/media-query-list",
    ".card{width:10px}@media invalid query, screen{.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-width",
    "descriptors/@media/width",
    ".card{width:10px}@media (width:1000px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-height",
    "descriptors/@media/height",
    ".card{width:10px}@media (height:760px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-orientation",
    "descriptors/@media/orientation",
    ".card{width:10px}@media (orientation:landscape){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-orientation-narrow",
    "descriptors/@media/orientation",
    ".card{width:10px}@media (orientation:landscape){.card{width:20px}}",
    {
      width: 10
    },
    "narrow"
  ],
  [
    "media-aspect-ratio",
    "descriptors/@media/aspect-ratio",
    ".card{width:10px}@media (aspect-ratio:25/19){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-min-aspect-ratio",
    "types/ratio",
    ".card{width:10px}@media (min-aspect-ratio:1/1){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-max-aspect-ratio",
    "types/ratio",
    ".card{width:10px}@media (max-aspect-ratio:1/1){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-and",
    "types/media-and",
    ".card{width:10px}@media (width > 600px) and (height < 800px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-or",
    "types/media-or",
    ".card{width:10px}@media (width > 1100px) or (height < 800px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-not",
    "types/media-not",
    ".card{width:10px}@media not (width > 1100px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-parentheses",
    "types/media-in-parens",
    ".card{width:10px}@media ((width > 600px) and (height < 800px)){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-condition",
    "types/media-condition",
    ".card{width:10px}@media not ((width > 1100px) or (height > 800px)){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-typed-condition",
    "types/media-condition-without-or",
    ".card{width:10px}@media screen and (width > 600px) and (height < 800px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-feature",
    "types/media-feature",
    ".card{width:10px}@media (width >= 1000px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-boolean",
    "types/mf-boolean",
    ".card{width:10px}@media (width){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-name",
    "types/mf-name",
    ".card{width:10px}@media (WIDTH:1000PX){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-plain",
    "types/mf-plain",
    ".card{width:10px}@media (min-width:600px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-value",
    "types/mf-value",
    ".card{width:10px}@media (height:47.5pc){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-comparison",
    "types/mf-comparison",
    ".card{width:10px}@media (1000px <= width){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-equal",
    "types/mf-eq",
    ".card{width:10px}@media (width = 1000px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-greater",
    "types/mf-gt",
    ".card{width:10px}@media (width > 1000px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-less",
    "types/mf-lt",
    ".card{width:10px}@media (width < 1001px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-chained-range",
    "types/mf-range",
    ".card{width:10px}@media (600px < width <= 1000px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-reversed-range",
    "types/mf-range",
    ".card{width:10px}@media (1000px >= width > 600px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-mixed-range-rejected",
    "types/mf-range",
    ".card{width:10px}@media (600px < width > 800px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-em-initial-font",
    "types/mf-value",
    ".card{width:10px}@media (width:62.5em){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-rem-initial-font",
    "types/mf-value",
    ".card{width:10px}@media (width:62.5rem){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-unknown-not",
    "types/general-enclosed",
    ".card{width:10px}@media not (unknown:1){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-unknown-or",
    "types/general-enclosed",
    ".card{width:10px}@media (unknown:1) or (width:1000px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-unknown-and",
    "types/general-enclosed",
    ".card{width:10px}@media (unknown:1) and (width:1000px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-unknown-nested",
    "types/general-enclosed",
    ".card{width:10px}@media not ((unknown:1) and (width:0px)){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-unknown-function",
    "types/general-enclosed",
    ".card{width:10px}@media (unknown:fn(1,2)), screen{.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-boolean-mix-rejected",
    "types/media-condition",
    ".card{width:10px}@media (width:1000px) and (height:760px) or (height:1px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-typed-or-rejected",
    "types/media-condition-without-or",
    ".card{width:10px}@media screen and (width:1000px) or (height:1px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-unit-gap-rejected",
    "types/mf-value",
    ".card{width:10px}@media (width:1000 px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-unitless-rejected",
    "types/mf-value",
    ".card{width:10px}@media (width:1000){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-hex-rejected",
    "types/mf-value",
    ".card{width:10px}@media (width:0x3e8px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-infinite-rejected",
    "types/mf-value",
    ".card{width:10px}@media (width:1e309px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-negative-range",
    "types/mf-range",
    ".card{width:10px}@media (width > -1px){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-and-function-rejected",
    "types/media-condition",
    ".card{width:10px}@media (width:1000px) and(height:760px){.card{width:20px}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-nested-lists",
    "atrules/@media",
    ".card{width:10px}@media print, screen{@media (width > 500px), (height > 1000px){.card{width:20px}}}",
    {
      width: 20
    },
    "sheet"
  ],
  [
    "media-nested-outer-false",
    "atrules/@media",
    ".card{width:10px}@media print{@media screen{.card{width:20px}}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-nested-inner-false",
    "atrules/@media",
    ".card{width:10px}@media screen{@media print{.card{width:20px}}}",
    {
      width: 10
    },
    "sheet"
  ],
  [
    "media-nested-restores-outer",
    "atrules/@media",
    ".card{width:10px}@media screen{@media print{.card{width:20px}}.card{width:30px}}",
    {
      width: 30
    },
    "sheet"
  ],
  [
    "media-restores-unconditional",
    "atrules/@media",
    "@media print{.card{width:20px}}.card{width:30px}",
    {
      width: 30
    },
    "sheet"
  ],
  [
    "media-keyword-case",
    "atrules/@media",
    "@MEDIA\tSCREEN AND (MIN-WIDTH:600PX){.card{width:20px}}",
    {
      width: 20
    },
    "sheet"
  ]
] as const;
