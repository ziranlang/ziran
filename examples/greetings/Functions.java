public class Functions {
    public static double twice(double value) {
        return value * 2;
    }

    public static String greet(String name) {
        return "Hello, " + name + "!";
    }

    public static String describe(String name, int value) {
        return greet(name) + " " + (int) twice(value);
    }
}
