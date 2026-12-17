import ziran.Statistics;
import ziran.Values;

public class Main {
    public static void main(String[] args) {
        var samples = Values.array(1, 2, 3);
        Statistics.appendSample(samples, 9, 3);
        System.out.println(Values.get(samples, 0));
        System.out.println(Statistics.average100(samples));
    }
}
