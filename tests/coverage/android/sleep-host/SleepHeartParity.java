import java.util.Arrays;
import java.util.HexFormat;
import kotlin.Unit;
import xyz.waozi.sleep.HeartKt;
import xyz.waozi.sleep.HeartMeasurement;
import xyz.waozi.sleep.HeartStream;

// Exercise the Gradle-compiled Sleep implementation alongside the Android coverage
// probe. Both run on the JVM here. No framework callbacks or radio operations are
// simulated.
public class SleepHeartParity {
    private static void equal(String label, Object app, Object probe) {
        if (!app.equals(probe)) {
            throw new AssertionError(label + " Sleep=" + app + " probe=" + probe);
        }
    }

    private static int packets;
    private static int batteries;

    private static void packet(byte[] data) {
        packets++;
        HeartMeasurement reading = HeartKt.heartMeasurement(data);
        StringBuilder result = new StringBuilder();
        if (reading == null) {
            result.append("invalid");
        } else {
            result.append(reading.getBpm());
            for (int interval : reading.getRr()) {
                result.append('/').append(interval);
            }
        }
        equal(HexFormat.of().formatHex(data), result.toString(),
            BleHeartRate.decode(data));
    }

    private static void battery(byte[] data) {
        batteries++;
        Integer level = HeartKt.monitorBattery(data);
        equal("battery " + Arrays.toString(data), level == null ? -1 : level,
            BleHeartRate.battery(data));
    }

    private final HeartStream stream = new HeartStream();
    private final int[] state = {-10000, 1, 1};
    private int last = -1;
    private int steps;

    private void sample(int time, byte... data) {
        HeartMeasurement reading = HeartKt.heartMeasurement(data);
        StringBuilder saved = new StringBuilder();
        if (reading == null) {
            stream.interrupt();
        } else {
            boolean accepted = stream.record(time, reading, false, row -> {
                saved.append(row);
                return Unit.INSTANCE;
            });
            equal("append at " + time, accepted, !saved.isEmpty());
        }
        String expected = saved.toString();
        if (!saved.isEmpty()) {
            last = time;
        } else {
            expected = reading == null || time <= last ? "rejected" : "suppressed";
        }
        equal("sample " + steps + " at " + time, expected,
            BleHeartRate.record(state, time, data));
        steps++;
    }

    public static void main(String[] args) {
        byte[] payload = {0, 40, 1, 2, 3, 4, 5, 6, 7, 8};
        packet(new byte[0]);
        battery(new byte[0]);
        battery(new byte[] {50, 0});
        for (int flags = 0; flags < 256; flags++) {
            payload[0] = (byte) flags;
            battery(new byte[] {(byte) flags});
            for (int length = 1; length <= payload.length; length++) {
                packet(Arrays.copyOf(payload, length));
            }
        }
        // Every possible unsigned wide pulse, with and without energy and RR data.
        for (int rate = 0; rate < 65536; rate++) {
            byte lo = (byte) rate;
            byte hi = (byte) (rate >> 8);
            packet(new byte[] {1, lo, hi});
            packet(new byte[] {31, lo, hi, 52, 18, 0, 4, -64, 3, -1, -1});
        }
        SleepHeartParity test = new SleepHeartParity();
        byte[] rr = {16, 61, -32, 3};
        byte[] plain = {0, 66};
        byte[] contactLost = {4, 64};
        test.sample(0, rr);
        test.sample(900, new byte[] {24, 62, -1, -1, -64, 3, 0, 4});
        test.sample(1000, contactLost);
        test.sample(1900, rr);
        test.sample(1900, rr);
        test.sample(2900, rr);
        test.sample(12899, new byte[] {0, 63});
        test.sample(12900, rr);
        test.sample(22900, new byte[] {0, 64});
        test.sample(23000, rr);
        test.sample(23100, contactLost);
        test.sample(23200, plain);
        test.sample(23300, new byte[] {0, 67});
        test.sample(23400, rr);
        System.out.println("Matched " + packets + " heart packets, " + batteries
            + " battery values and " + test.steps + " stream steps");
    }
}
