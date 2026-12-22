// Every tag gives the property a number.
function Label(props) {
  return props.start + 1;
}
console.log(<Label start={1} />, <Label start={2.5} />);
// ---
// One tag gives a number, the other a text.
function Label(props) {
  return props.start + 1;
}
console.log(<Label start={1} />, <Label start="5" />);
// ---
// One tag leaves the property out.
function Label(props) {
  return props.start + 1;
}
console.log(<Label start={1} />, <Label />);
// ---
// A spread brings properties from elsewhere.
const other = { start: "5" };
function Label(props) {
  return props.start + 1;
}
console.log(<Label {...other} />, <Label start={1} />);
// ---
// The children are a list.
function Count(props) {
  return props.children.length + props.start;
}
console.log(<Count start={1}><b /><b /></Count>);
// ---
// A component the entry exports can be called with anything.
export function Label(props) {
  return props.start + 1;
}
console.log(<Label start="5" />);
