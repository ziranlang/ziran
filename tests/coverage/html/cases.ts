export const cases = [
  {id:"maxlength-utf16",feature:"attributes/input/maxlength",description:"A supplementary character consumes two UTF-16 units"},
  {id:"maxlength-replacement",feature:"attributes/input/maxlength",description:"Replacing selected text makes its UTF-16 capacity available"},
  {id:"selection-replacement",feature:"sections/form-control-infrastructure.html#textFieldSelection",description:"Replace a selected Unicode character"},
  {id:"selection-backward",feature:"sections/form-control-infrastructure.html#textFieldSelection",description:"A backward selection replaces the same range"},
] as const;
