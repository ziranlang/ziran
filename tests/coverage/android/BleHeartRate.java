// Bluetooth Heart Rate Service 1.0, section 3.1.1. Input is unsigned octets.
// Print BPM followed by each RR interval in 1/1024 s. Sleep discards measurements
// with lost sensor contact, reserved flags or incomplete optional fields.
public class BleHeartRate {
    static int word(int[] packet, int offset) {
        return packet[offset] | (packet[offset + 1] << 8);
    }

    static String decode(int[] packet) {
        if (packet.length < 2)
            return "invalid";
        int flags = packet[0];
        if ((flags & 224) != 0 || (flags & 6) == 4)
            return "invalid";
        int offset = 2 + (flags & 1);
        if ((flags & 8) != 0)
            offset += 2;
        int remaining = packet.length - offset;
        if ((flags & 16) == 0) {
            if (remaining != 0)
                return "invalid";
        } else if (remaining < 2 || remaining % 2 != 0)
            return "invalid";
        int bpm = packet[1];
        if ((flags & 1) != 0)
            bpm = word(packet, 1);
        if (bpm < 1 || bpm > 300)
            return "invalid";
        String result = "" + bpm;
        for (int i = offset; i < packet.length; i += 2) {
            result = result + "/" + word(packet, i);
        }
        return result;
    }

    public static void main(String[] args) {
        System.out.println(decode(new int[] {31, 4, 1, 52, 18, 0, 4, 192, 3, 64, 4}));
        System.out.println(decode(new int[] {22, 60, 0, 4}));
        System.out.println(decode(new int[] {8, 60, 0, 0}));
        System.out.println(decode(new int[] {2, 60}));
        System.out.println(decode(new int[] {0, 255}));
        System.out.println(decode(new int[] {1, 0, 1}));
        System.out.println(decode(new int[] {}));
        System.out.println(decode(new int[] {0, 0}));
        System.out.println(decode(new int[] {1, 45, 1}));
        System.out.println(decode(new int[] {0}));
        System.out.println(decode(new int[] {4, 60}));
        System.out.println(decode(new int[] {32, 60}));
        System.out.println(decode(new int[] {1, 60}));
        System.out.println(decode(new int[] {8, 60, 1}));
        System.out.println(decode(new int[] {24, 60, 1, 2}));
        System.out.println(decode(new int[] {16, 60}));
        System.out.println(decode(new int[] {16, 60, 0, 4, 1}));
        System.out.println(decode(new int[] {0, 60, 0, 4}));
    }
}
