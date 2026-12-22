export default (
  <window title="elements" w={360} h={360} bg="#1a1a1a">
    <div padding={16} color="#fff">
      <h1 color="#fff">Elements</h1>
      <p color="#ccc">
        A <strong>paragraph</strong> with <em>inline</em> text and{" "}
        <a color="#6cf">a link</a>.
      </p>
      <hr />
      <ul>
        <li color="#ddd">one</li>
        <li color="#ddd">two</li>
      </ul>
      <table>
        <tr>
          <td bg="#222" color="#fff">
            A
          </td>
          <td bg="#222" color="#fff">
            B
          </td>
        </tr>
        <tr>
          <td bg="#222" color="#fff">
            C
          </td>
          <td bg="#222" color="#fff">
            D
          </td>
        </tr>
      </table>
      <input value="placeholder" />
      <img width={120} height={60} />
    </div>
  </window>
);
