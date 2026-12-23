/* Text that user-select allows to select, beside text that it does not. */
const flag = "🇵🇾";
let text = "";
let clicks = 0;

export default () => {
  return (
    <window title="Select text" w={600} h={640}>
      <div style="display:flex;flex-direction:column;font-size:20px;color:black;background:white">
        <p style="margin:0;height:40px">Not selectable</p>
        <p style="margin:0;height:40px;user-select:text">One two-three {flag}👩🏽‍🚀 end</p>
        <div style="user-select:text">
          <p style="margin:0;height:40px">
            First <b>bold</b> <span style="user-select:none">hidden</span> words
          </p>
          <button style="height:40px">Label</button>
          <p style="margin:0;height:40px;width:90px;overflow:hidden;white-space:nowrap;text-overflow:ellipsis">
            Cut off at the end
          </p>
          <p style="margin:0;height:80px;width:120px;text-align:right;text-transform:uppercase">
            wrap in <br /> several lines
          </p>
        </div>
        <p style="margin:0;height:40px;user-select:all">All of it</p>
        <p
          style="margin:0;height:40px;user-select:text"
          onClick={() => {
            clicks++;
            console.log("click");
          }}
        >
          Clicked {clicks}
        </p>
        <textarea
          id="field"
          style="height:120px;width:500px;font-size:20px"
          value={text}
          onInput={(value: string) => {
            text = value;
            console.log("field " + JSON.stringify(value));
          }}
        />
      </div>
    </window>
  );
};
