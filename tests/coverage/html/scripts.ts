import type { MarkupCase } from "./markup.ts";

export const scripts: MarkupCase[] = [
  {
    id: "script-escape-start",
    feature: "sections/parsing.html#script-data-escape-start-state",
    context: "div",
    input: "<script><!x<script>one</script>two</script><p>after",
    expected: "<script><!x<script>one</script>two<p>after</p>"
  },
  {
    id: "script-escape-start-reconsume",
    feature: "sections/parsing.html#script-data-escape-start-state",
    context: "div",
    input: "<script><!<script>one</script>two</script><p>after",
    expected: "<script><!<script>one</script>two<p>after</p>"
  },
  {
    id: "script-escape-start-dash",
    feature: "sections/parsing.html#script-data-escape-start-dash-state",
    context: "div",
    input: "<script><!-x<script>one</script>two</script><p>after",
    expected: "<script><!-x<script>one</script>two<p>after</p>"
  },
  {
    id: "script-escape-start-dash-reconsume",
    feature: "sections/parsing.html#script-data-escape-start-dash-state",
    context: "div",
    input: "<script><!-<script>one</script>two</script><p>after",
    expected: "<script><!-<script>one</script>two<p>after</p>"
  },
  {
    id: "script-escaped-text",
    feature: "sections/parsing.html#script-data-escaped-state",
    context: "div",
    input: "<script><!--one &amp; two</script><p>after",
    expected: "<script><!--one &amp; two</script><p>after</p>"
  },
  {
    id: "script-escaped-null",
    feature: "sections/parsing.html#script-data-escaped-state",
    context: "div",
    input: "<script><!--one\u0000two</script><p>after",
    expected: "<script><!--one�two</script><p>after</p>"
  },
  {
    id: "script-escaped-dash-less-than",
    feature: "sections/parsing.html#script-data-escaped-dash-state",
    context: "div",
    input: "<script><!--one-<script>two</script>three</script><p>after",
    expected: "<script><!--one-<script>two</script>three</script><p>after</p>"
  },
  {
    id: "script-escaped-dash-null",
    feature: "sections/parsing.html#script-data-escaped-dash-state",
    context: "div",
    input: "<script><!--one-\u0000<script>two</script>three</script><p>after",
    expected: "<script><!--one-�<script>two</script>three</script><p>after</p>"
  },
  {
    id: "script-escaped-dash-dash-exit",
    feature: "sections/parsing.html#script-data-escaped-dash-dash-state",
    context: "div",
    input: "<script><!--one--><script>two</script>three</script><p>after",
    expected: "<script><!--one--><script>two</script>three<p>after</p>"
  },
  {
    id: "script-escaped-dash-dash-less-than",
    feature: "sections/parsing.html#script-data-escaped-dash-dash-state",
    context: "div",
    input: "<script><!--one---<script>two</script>three</script><p>after",
    expected: "<script><!--one---<script>two</script>three</script><p>after</p>"
  },
  {
    id: "script-escaped-less-than-reconsume",
    feature: "sections/parsing.html#script-data-escaped-less-than-sign-state",
    context: "div",
    input: "<script><!--<<script>one</script>two</script><p>after",
    expected: "<script><!--<<script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-escaped-less-than-not-script",
    feature: "sections/parsing.html#script-data-escaped-less-than-sign-state",
    context: "div",
    input: "<script><!--<scripture>one</script>two</script><p>after",
    expected: "<script><!--<scripture>one</script>two<p>after</p>"
  },
  {
    id: "script-escaped-end-open",
    feature: "sections/parsing.html#script-data-escaped-end-tag-open-state",
    context: "div",
    input: "<script><!--</!script><script>one</script>two</script><p>after",
    expected: "<script><!--</!script><script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-escaped-end-open-reconsume",
    feature: "sections/parsing.html#script-data-escaped-end-tag-open-state",
    context: "div",
    input: "<script><!--</<script>one</script>two</script><p>after",
    expected: "<script><!--</<script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-escaped-end-name",
    feature: "sections/parsing.html#script-data-escaped-end-tag-name-state",
    context: "div",
    input: "<script><!--one</ScRiPt data=x>two</script><p>after",
    expected: "<script><!--one</script>two<p>after</p>"
  },
  {
    id: "script-escaped-end-name-nonmatch",
    feature: "sections/parsing.html#script-data-escaped-end-tag-name-state",
    context: "div",
    input: "<script><!--one</scripture><script>two</script>three</script><p>after",
    expected:
      "<script><!--one</scripture><script>two</script>three</script><p>after</p>"
  },
  {
    id: "script-double-start-casefold",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<ScRiPt>one</sCrIpT>two</script><p>after",
    expected: "<script><!--<ScRiPt>one</sCrIpT>two</script><p>after</p>"
  },
  {
    id: "script-double-start-nonletter",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script!><script>one</script>two</script><p>after",
    expected: "<script><!--<script!><script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-long-word",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<scriptscriptscript><script>one</script>two</script><p>after",
    expected:
      "<script><!--<scriptscriptscript><script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-space",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script one</script>two</script><p>after",
    expected: "<script><!--<script one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-tab",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script\tone</script>two</script><p>after",
    expected: "<script><!--<script\tone</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-newline",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script\none</script>two</script><p>after",
    expected: "<script><!--<script\none</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-form-feed",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script\fone</script>two</script><p>after",
    expected: "<script><!--<script\fone</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-slash",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script/one</script>two</script><p>after",
    expected: "<script><!--<script/one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-start-greater-than",
    feature: "sections/parsing.html#script-data-double-escape-start-state",
    context: "div",
    input: "<script><!--<script>one</script>two</script><p>after",
    expected: "<script><!--<script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-escaped-end-literal",
    feature: "sections/parsing.html#script-data-double-escaped-state",
    context: "div",
    input: "<script><!--<script>one</script>two</script><p>after",
    expected: "<script><!--<script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-escaped-null",
    feature: "sections/parsing.html#script-data-double-escaped-state",
    context: "div",
    input: "<script><!--<script>one\u0000</script>two</script><p>after",
    expected: "<script><!--<script>one�</script>two</script><p>after</p>"
  },
  {
    id: "script-double-dash-less-than",
    feature: "sections/parsing.html#script-data-double-escaped-dash-state",
    context: "div",
    input: "<script><!--<script>one-</script>two</script><p>after",
    expected: "<script><!--<script>one-</script>two</script><p>after</p>"
  },
  {
    id: "script-double-dash-null",
    feature: "sections/parsing.html#script-data-double-escaped-dash-state",
    context: "div",
    input: "<script><!--<script>one-\u0000</script>two</script><p>after",
    expected: "<script><!--<script>one-�</script>two</script><p>after</p>"
  },
  {
    id: "script-double-dash-dash-exit",
    feature: "sections/parsing.html#script-data-double-escaped-dash-dash-state",
    context: "div",
    input: "<script><!--<script>one-->two</script><p>after",
    expected: "<script><!--<script>one-->two</script><p>after</p>"
  },
  {
    id: "script-double-dash-dash-less-than",
    feature: "sections/parsing.html#script-data-double-escaped-dash-dash-state",
    context: "div",
    input: "<script><!--<script>one--</script>two</script><p>after",
    expected: "<script><!--<script>one--</script>two</script><p>after</p>"
  },
  {
    id: "script-double-dash-dash-null",
    feature: "sections/parsing.html#script-data-double-escaped-dash-dash-state",
    context: "div",
    input: "<script><!--<script>one--\u0000</script>two</script><p>after",
    expected: "<script><!--<script>one--�</script>two</script><p>after</p>"
  },
  {
    id: "script-double-less-than-reconsume",
    feature: "sections/parsing.html#script-data-double-escaped-less-than-sign-state",
    context: "div",
    input: "<script><!--<script><<x>one</script>two</script><p>after",
    expected: "<script><!--<script><<x>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-less-than-slash",
    feature: "sections/parsing.html#script-data-double-escaped-less-than-sign-state",
    context: "div",
    input: "<script><!--<script></script>one</script><p>after",
    expected: "<script><!--<script></script>one</script><p>after</p>"
  },
  {
    id: "script-double-end-nonmatch",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></scripture>one</script>two</script><p>after",
    expected: "<script><!--<script></scripture>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-end-nonletter",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script!>one</script>two</script><p>after",
    expected: "<script><!--<script></script!>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-end-reenter",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script><script>one</script>two</script><p>after",
    expected:
      "<script><!--<script></script><script>one</script>two</script><p>after</p>"
  },
  {
    id: "script-double-end-space",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script one</script>two</script><p>after",
    expected: "<script><!--<script></script one</script>two<p>after</p>"
  },
  {
    id: "script-double-end-tab",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script\tone</script>two</script><p>after",
    expected: "<script><!--<script></script\tone</script>two<p>after</p>"
  },
  {
    id: "script-double-end-newline",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script\none</script>two</script><p>after",
    expected: "<script><!--<script></script\none</script>two<p>after</p>"
  },
  {
    id: "script-double-end-form-feed",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script\fone</script>two</script><p>after",
    expected: "<script><!--<script></script\fone</script>two<p>after</p>"
  },
  {
    id: "script-double-end-slash",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script/one</script>two</script><p>after",
    expected: "<script><!--<script></script/one</script>two<p>after</p>"
  },
  {
    id: "script-double-end-greater-than",
    feature: "sections/parsing.html#script-data-double-escape-end-state",
    context: "div",
    input: "<script><!--<script></script>one</script>two</script><p>after",
    expected: "<script><!--<script></script>one</script>two<p>after</p>"
  },
  {
    id: "script-eof-0",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!",
    expected: "<script><!</script>"
  },
  {
    id: "script-eof-1",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!-",
    expected: "<script><!-</script>"
  },
  {
    id: "script-eof-2",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--",
    expected: "<script><!--</script>"
  },
  {
    id: "script-eof-3",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--x-",
    expected: "<script><!--x-</script>"
  },
  {
    id: "script-eof-4",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--x--",
    expected: "<script><!--x--</script>"
  },
  {
    id: "script-eof-5",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<",
    expected: "<script><!--<</script>"
  },
  {
    id: "script-eof-6",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--</",
    expected: "<script><!--</</script>"
  },
  {
    id: "script-eof-7",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--</scrip",
    expected: "<script><!--</scrip</script>"
  },
  {
    id: "script-eof-8",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<scrip",
    expected: "<script><!--<scrip</script>"
  },
  {
    id: "script-eof-9",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script>",
    expected: "<script><!--<script></script>"
  },
  {
    id: "script-eof-10",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script>x-",
    expected: "<script><!--<script>x-</script>"
  },
  {
    id: "script-eof-11",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script>x--",
    expected: "<script><!--<script>x--</script>"
  },
  {
    id: "script-eof-12",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script><",
    expected: "<script><!--<script><</script>"
  },
  {
    id: "script-eof-13",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script></",
    expected: "<script><!--<script></</script>"
  },
  {
    id: "script-eof-14",
    feature: "sections/parsing.html#script-data-state",
    context: "div",
    input: "<script><!--<script></scrip",
    expected: "<script><!--<script></scrip</script>"
  },
  {
    id: "script-template-content",
    feature: "sections/parsing.html#script-data-double-escaped-state",
    context: "div",
    input:
      "<template><script><!--<script>one</script>two</script><p>after</template>end",
    expected:
      "<template><script><!--<script>one</script>two</script><p>after</p></template>end"
  },
  {
    id: "script-document-head",
    feature: "sections/parsing.html#script-data-double-escaped-state",
    context: "html",
    document: true,
    input: "<!doctype html><script><!--<script>one</script>two</script><p>after",
    expected:
      "<!DOCTYPE html><html><head><script><!--<script>one</script>two</script></head><body><p>after</p></body></html>"
  },
  {
    id: "script-context-no-end-tag",
    feature: "sections/parsing.html#parsing-html-fragments",
    context: "script",
    input: "<!--<script>one</script>two</script><p>after",
    expected: "&lt;!--&lt;script&gt;one&lt;/script&gt;two&lt;/script&gt;&lt;p&gt;after"
  }
];
