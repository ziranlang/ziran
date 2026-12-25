import { print } from "ziran";

export function main() {
  const host = document.createElement("div");
  document.body.append(host);
  host.innerHTML =
    "<input form=f name=early><form id=f><input id=a name=one><input type=image name=picture><input type=radio name=r value=x checked><fieldset><input type=radio name=r value=y></fieldset><input form=g name=other><img name=photo></form><form id=g></form><button form=f name=late></button>";
  const f: any = host.children[1],
    g: any = host.children[2],
    controls = f.elements;
  print(
    [
      f.length,
      controls.length,
      f[0] === f.early,
      f["1"] === f.one,
      f.a === f.one,
      f[f.length - 1] === f.late,
      g.other.name,
      f.other === undefined,
      f.picture === undefined,
      f.photo.localName
    ].join("|")
  );
  print(
    [
      f.missing === undefined,
      f[99] === undefined,
      f[""] === undefined,
      "early" in f,
      "missing" in f,
      Object.keys(f).join(",")
    ].join("|")
  );
  const group = f.r;
  print(
    [
      group instanceof window.RadioNodeList,
      group.length,
      group.value,
      group[0] === f[2]
    ].join("|")
  );
  group.value = "y";
  print([group.value, group[0].checked, group[1].checked].join("|"));
  group[1].name = "second";
  print([group.length, f.r === group[0], f.second.value].join("|"));
  const first = f.one;
  first.name = "new";
  first.id = "renamed";
  print(
    [
      f.one === first,
      f.a === first,
      f.new === first,
      controls.namedItem("one") === null
    ].join("|")
  );
  first.remove();
  print([f.one === undefined, f.new === undefined, f.length].join("|"));
  const late = f.late;
  late.setAttribute("form", "g");
  print([f.late === undefined, g.late === late, f.length, g.length].join("|"));
  const early = f.early;
  f.id = "renamedForm";
  print([f.early === undefined, early.form === null, f.length].join("|"));
  f.innerHTML =
    "<input name=length><button name=reset></button><input name=elements><input name=action><input name=constructor><input name=01><input name=99><input name=0><input name=toString>";
  print(
    [
      f.length === controls[0],
      f.reset === controls[1],
      f.elements === controls[2],
      f.action === controls[3],
      f.constructor === controls[4],
      f["01"] === controls[5],
      f[99] === undefined,
      f[0] === controls[0],
      f.toString === controls[8]
    ].join("|")
  );
  print(
    [
      Object.prototype.hasOwnProperty.call(f, "reset"),
      Object.prototype.hasOwnProperty.call(f, "0"),
      Object.keys(f).join(",")
    ].join("|")
  );
  f.innerHTML = "<input id=z><input name=z><button name=z></button><img name=z>";
  const names = f.z;
  print([names.length, names[0].id, names[2].localName].join("|"));
  f.replaceChildren();
  print(
    [
      f.length,
      names.length,
      f.z === undefined,
      typeof f.reset,
      f.elements === controls
    ].join("|")
  );
  f.innerHTML =
    "<img name=logo><img name=logo><input name=spare><input name=-1><input name=π>";
  const logos = f.logo,
    spare = f.spare;
  print(
    [
      logos instanceof window.RadioNodeList,
      logos.length,
      logos[1].localName,
      f.length,
      f[-1] === controls[1],
      f["π"] === controls[2]
    ].join("|")
  );
  spare.name = "logo";
  print([f.logo === spare, f.spare === spare, logos.length].join("|"));
  spare.remove();
  f.append(spare);
  print([f.spare === undefined, f.logo === spare].join("|"));
  const named = Object.getOwnPropertyDescriptor(f, "logo");
  const indexed = Object.getOwnPropertyDescriptor(f, "0");
  print(
    [
      named.value === spare,
      named.enumerable,
      named.writable,
      indexed.value === f[0],
      indexed.enumerable,
      indexed.writable
    ].join("|")
  );
  f.innerHTML = "<input name=same><input name=same>";
  const matches = f.same;
  early.setAttribute("form", "renamedForm");
  early.name = "same";
  print([matches.length, matches[0] === early, f.length].join("|"));
  early.removeAttribute("form");
  print([matches.length, f.length, f[0] === matches[0]].join("|"));
}
