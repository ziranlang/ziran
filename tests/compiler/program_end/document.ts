import { print } from "ziran";

function run(text: string) {
  const script = document.createElement("script");
  script.textContent = text;
  document.head.append(script);
}

export function main() {
  document.title = "  A  B  ";
  print(document.title);
  print(window.document === document, typeof window.Function);
  // Lists of the document take numbers.
  const data = new DataTransfer();
  data.setData("text/plain", "text");
  print(data.items.length, data.items[0]?.kind);
  // The promises of a navigation count as handled, so nothing is lost here.
  navigation.onnavigate = (event) => event.preventDefault();
  navigation.navigate("#one").finished.catch((error) => print(error.name));
  navigation.navigate("#two");
  // Scripts bring libraries, classes and shared parents of their own.
  const page = window as any;
  page.count = 1;
  run("window.count++; window.text = 1 + [3, 1, 2].toSorted().join('-');");
  run("try { window.none.x } catch (error) { window.caught = error.toString(); }");
  run("class A { x() { return 1; } } class B extends A {} window.made = new B();");
  run("class C { x() { return 2; } } window.second = new C();");
  run("window.date = new Date(5); window.DateOfScript = Date;");
  print(page.count, page.text, page.caught);
  print(page.made.x(), page.second.x());
  print(page.date.getTime(), page.date instanceof Date, page.DateOfScript === Date);
  run("window.error = String(new Error('e')) + new window.TypeError('t');");
  run("window.tag = Object.prototype.toString.call([].values());");
  print(page.error, page.tag);
  // The third one meets a parent that nobody has given a name yet.
  const steps = "Object.getPrototypeOf(async function* () {}).prototype";
  for (const value of ["Iterator", steps, "Iterator"]) {
    print(typeof new page.Function("return " + value)());
  }
}
