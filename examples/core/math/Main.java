import ziran.MathRange;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        int[] samples = {10, 20, 30, 40, 50, 60};
        var range = MathRange.plan(samples.length, -2);
        int count = (int) Values.get(range, "count");
        int first = (int) Values.get(range, "first");
        int step = (int) Values.get(range, "step");
        for (int i = 0; i < count; i++) {
            System.out.println(samples[first + i * step]);
        }
    }
}
