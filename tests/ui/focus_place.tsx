/* A page without React. A field that appears above another one takes neither its focus
 * nor its text. In a loop only a key tells which field is which. */
let shown = 0;
let rows = ["a", "b"];
setInterval(() => {
  shown++;
  if (shown === 3) {
    rows = ["new", "a", "b"];
  }
  console.log("draw", shown);
}, 1500);

export default () => (
  <window title="Focus place" w={400} h={600}>
    <div>
      {shown >= 3 && (
        <input
          defaultValue="above"
          onInput={(text: string) => console.log("above", text)}
        />
      )}
      <input
        defaultValue="own"
        autoFocus={true}
        onInput={(text: string) => console.log("own", text)}
      />
      {rows.map((name) => (
        <input
          key={name}
          defaultValue={name}
          onInput={(text: string) => console.log(name, text)}
        />
      ))}
    </div>
  </window>
);
