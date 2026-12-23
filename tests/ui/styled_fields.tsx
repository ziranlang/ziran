/* Fields with `appearance: auto`: the first three have colors of their own. */
const own = "background: #203040; color: #ffffff; border: 2px solid #40c080";

export default () => (
  <window title="Styled fields" w={400} h={200}>
    <main style="position: relative; width: 400px; height: 200px; background: #101820">
      {[own, own, own, ""].map((style, index) => {
        const place = `appearance: auto; position: absolute; left: 20px; top: ${20 + index * 44}px; width: 200px; height: 32px; ${style}`;
        return index === 1 ? (
          <input key={index} style={place} value="Text" />
        ) : index === 2 ? (
          <button key={index} style={place}>
            Button
          </button>
        ) : (
          <select key={index} style={place}>
            <option>List</option>
          </select>
        );
      })}
    </main>
  </window>
);
