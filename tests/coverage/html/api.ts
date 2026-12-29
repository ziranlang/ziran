// Each program uses the public web API directly. There is no JS host, DOM shim
// or polyfill in the measured process. Multiple anchors are explicit references
// to the same observable behavior, e.g. an algorithm and its public interface.
// An isolated program needs shared memory, which browsers allow only a document
// with cross-origin isolation. A network program loses and regains its network.
// The lines of an input are what the user does, as src/ui/html/dom_user_input.h says.
// They reach the page through the host, never through an event that the page makes.
export type ApiProbe = {
  features: string[];
  body: string;
  expected: string;
  host?: "isolated" | "network";
  input?: string;
};
export const programs: ApiProbe[] = [];

type Expected = string | number | boolean;

export function api(chapter: string) {
  function script(anchors: string, body: string, expected: Expected) {
    // Check fixture syntax even when the first global is unavailable in Ziran.
    new Function("print", '"use strict";\n' + body);
    const features = anchors
      .split(" ")
      .map((anchor) =>
        chapter === "attributes"
          ? `attributes/${anchor.replaceAll("_", " ")}`
          : `sections/${chapter}.html#${anchor}`
      );
    programs.push({ features, body, expected: String(expected) });
  }
  function check(anchors: string, expression: string, expected: Expected, setup = "") {
    script(anchors, `${setup}\nprint(${expression});`, expected);
  }
  function element(
    anchors: string,
    markup: string,
    expression: string,
    expected: Expected,
    setup = ""
  ) {
    check(
      anchors,
      expression,
      expected,
      `const host = document.createElement("div");
      host.innerHTML = ${JSON.stringify(markup)};
      document.body.append(host);
      const el = host.firstElementChild;
      ${setup}`
    );
  }
  return { check, script, element };
}

// Members sharing one program each have an observable assertion in its body.
export function verify(
  members: string[],
  body: string,
  host?: ApiProbe["host"],
  input?: string
) {
  programs.push({
    features: members.map((m) =>
      m.startsWith("sections/")
        ? m
        : `DOM ${/^[a-z-]+\//.test(m) ? m : (m.includes("(") ? "method/" : "attribute/") + m}`
    ),
    body,
    expected: "true",
    ...(host ? { host } : {}),
    ...(input ? { input } : {})
  });
}
