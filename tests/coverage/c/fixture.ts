export type Case = {
  id: string;
  feature: string;
  apis?: string[];
  source: string;
  oracleSource?: string;
  diagnostic?: RegExp;
  abort?: boolean;
  typedComplex?: boolean;
};

export function fixture(
  id: string,
  section: string,
  body: string,
  declarations = "",
  headers = ""
): Case {
  return {
    id,
    feature: `section/${section}`,
    source: `#include <assert.h>\n${headers}\n${declarations}\nint main(void) {\n${body}\nreturn 0;\n}\n`
  };
}

export function suite(prefix: string, headers = "") {
  const cases: Case[] = [];
  function add(section: string, id: string, body: string, declarations = "") {
    const includes = headers
      .split(" ")
      .filter(Boolean)
      .map((name) => `#include <${name}.h>`)
      .join("\n");
    const test = fixture(id, prefix + section, body, declarations, includes);
    cases.push(test);
    return test;
  }
  return { cases, add };
}
