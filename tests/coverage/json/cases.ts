export interface JsonCase {
  id: string;
  feature: string;
  input: string;
  accepted: boolean;
}

const valid: [string, string][] = [
  ["JSON-text", ' \t\n\r[true,false,null,1,"text",{}] \t\n\r'],
  ["begin-array", " [1]"],
  ["begin-object", ' {"a":1}'],
  ["end-array", "[1 ] "],
  ["end-object", '{"a":1 } '],
  ["name-separator", '{"a" \t: \n1}'],
  ["value-separator", "[1 \t, \n2]"],
  ["ws", "\t\r\n false \t\r\n"],
  ["value", '[null,true,false,"x",1,[],{}]'],
  ["false", "false"],
  ["null", "null"],
  ["true", "true"],
  ["object", '{"empty":{},"items":[1,2]}'],
  ["member", '{"ключ":"値","":null}'],
  ["array", "[[],[1,2],null]"],
  ["number", "[-12,0,1.25,3e2,-4.5e-2]"],
  ["decimal-point", "0.125"],
  ["digit1-9", "[1,2,3,4,5,6,7,8,9,123456789]"],
  ["e", "[1e2,1E2]"],
  ["exp", "[1e2,1e+2,1e-2]"],
  ["frac", "[-0.25,10.005]"],
  ["int", "[0,-0,9,1000,-1234]"],
  ["minus", "[-1,-0.5,-1e-2]"],
  ["plus", "1e+3"],
  ["zero", "[0,0.0,0e0]"],
  ["string", '"text"'],
  ["char", '"é日本語😀"'],
  ["escape", '"\\\"\\\\\\/\\b\\f\\n\\r\\t\\u0061\\uD83D\\uDE00"'],
  ["quotation-mark", '["","\\\""]'],
  ["unescaped", '"a b!#$%&()*+,-./:;<=>?@[]^_`{|}~"']
];

const invalid: [string, string, string][] = [
  ["empty-input", "JSON-text", ""],
  ["extra-value", "JSON-text", "true false"],
  ["trailing-garbage", "JSON-text", "{}x"],
  ["non-json-whitespace", "ws", "\u00a0null"],
  ["unterminated-array", "end-array", "[1"],
  ["unterminated-object", "end-object", '{"a":1'],
  ["missing-colon", "name-separator", '{"a" 1}'],
  ["missing-comma", "value-separator", "[1 2]"],
  ["trailing-array-comma", "array", "[1,]"],
  ["trailing-object-comma", "object", '{"a":1,}'],
  ["unquoted-member", "member", "{a:1}"],
  ["leading-zero", "int", "01"],
  ["leading-plus", "plus", "+1"],
  ["missing-fraction", "frac", "1."],
  ["missing-integer", "number", ".1"],
  ["missing-exponent", "exp", "1e+"],
  ["upper-boolean", "true", "True"],
  ["upper-null", "null", "NULL"],
  ["nonfinite-number", "number", "NaN"],
  ["single-quotes", "quotation-mark", "'text'"],
  ["raw-newline", "char", '"line\nbreak"'],
  ["unknown-escape", "escape", '"\\x41"'],
  ["short-unicode-escape", "escape", '"\\u12"'],
  ["comment", "value", "/* comment */ null"]
];

export const cases: JsonCase[] = [
  ...valid.map(([feature, input]) => ({
    id: `valid-${feature}`,
    feature,
    input,
    accepted: true
  })),
  ...invalid.map(([id, feature, input]) => ({
    id,
    feature,
    input,
    accepted: false
  }))
];
