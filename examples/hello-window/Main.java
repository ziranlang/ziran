import ziran.React;

public class Main {
    public static Object zx_view() {
        return React.createElement("window",
            React.props("title", "hello", "w", 320, "h", 200, "bg", "#101010"),
            React.createElement("div", React.props("padding", 20),
                React.createElement("h1", React.props("color", "#fff"), "hello world")));
    }
}
