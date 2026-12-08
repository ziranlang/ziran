export const cases = [
  {
    id: "maxlength-utf16",
    feature: "attributes/input/maxlength",
    description: "A supplementary character consumes two UTF-16 units"
  },
  {
    id: "maxlength-replacement",
    feature: "attributes/input/maxlength",
    description: "Replacing selected text makes its UTF-16 capacity available"
  },
  {
    id: "selection-replacement",
    feature: "sections/form-control-infrastructure.html#textFieldSelection",
    description: "Replace a selected Unicode character"
  },
  {
    id: "selection-backward",
    feature: "sections/form-control-infrastructure.html#textFieldSelection",
    description: "A backward selection replaces the same range"
  },
  {
    id: "range-default",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Missing range values use the midpoint of the default bounds"
  },
  {
    id: "range-invalid",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Invalid, nonfinite and non-HTML numbers use the range default"
  },
  {
    id: "range-reversed",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Reversed bounds fix the value at the minimum"
  },
  {
    id: "range-min",
    feature: "attributes/input/min",
    description: "Range values clamp to a decimal minimum"
  },
  {
    id: "range-max",
    feature: "attributes/input/max",
    description: "Range values clamp to a decimal maximum"
  },
  {
    id: "range-step-tie",
    feature: "attributes/input/step",
    description: "Equally close range steps round in the positive direction"
  },
  {
    id: "range-step-bound",
    feature: "attributes/input/step",
    description: "The last permitted step stays within the maximum"
  },
  {
    id: "range-decimal-bound",
    feature: "attributes/input/step",
    description: "A decimal endpoint below a step excludes that step"
  },
  {
    id: "range-step-base",
    feature: "attributes/input/step",
    description: "A default value provides the step base when min is absent"
  },
  {
    id: "range-any",
    feature: "attributes/input/step",
    description: "Continuous range values retain fractional precision"
  },
  {
    id: "range-invalid-step",
    feature: "attributes/input/step",
    description: "Invalid and nonpositive steps use the default step"
  },
  {
    id: "range-negative",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Negative ranges retain decimal steps"
  },
  {
    id: "range-large",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Large finite endpoints do not overflow midpoint calculation"
  },
  {
    id: "range-tiny",
    feature: "sections/input.html#range-state-(type=range)",
    description: "Tiny finite continuous ranges retain their value"
  }
] as const;
