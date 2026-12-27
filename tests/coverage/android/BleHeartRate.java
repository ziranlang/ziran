// Bluetooth Heart Rate Service 1.0, section 3.1.1. Android supplies signed bytes.
// Print BPM followed by each RR interval in 1/1024 s. Sleep discards measurements
// with lost sensor contact, reserved flags or incomplete optional fields.
public class BleHeartRate {
    static int word(byte[] packet, int offset) {
        return (packet[offset] & 255) | ((packet[offset + 1] & 255) << 8);
    }

    static int bpm(byte[] packet) {
        return (packet[0] & 1) == 0 ? packet[1] & 255 : word(packet, 1);
    }

    // The end of the packet is a valid offset for BPM-only measurements.
    static int rrOffset(byte[] packet) {
        if (packet.length < 2)
            return -1;
        int flags = packet[0] & 255;
        if ((flags & 224) != 0 || (flags & 6) == 4)
            return -1;
        int offset = 2 + (flags & 1);
        if ((flags & 8) != 0)
            offset += 2;
        int remaining = packet.length - offset;
        if ((flags & 16) == 0) {
            if (remaining != 0)
                return -1;
        } else if (remaining < 2 || remaining % 2 != 0)
            return -1;
        int rate = bpm(packet);
        if (rate < 1 || rate > 300)
            return -1;
        return offset;
    }

    static String decode(byte[] packet) {
        int offset = rrOffset(packet);
        if (offset < 0)
            return "invalid";
        String result = "" + bpm(packet);
        for (int i = offset; i < packet.length; i += 2) {
            result = result + "/" + word(packet, i);
        }
        return result;
    }

    // Battery Level (0x2A19) is a single percentage, including a genuine 0%.
    static int battery(byte[] packet) {
        if (packet.length != 1)
            return -1;
        int level = packet[0] & 255;
        return level <= 100 ? level : -1;
    }

    // State: last accepted elapsed time, RR interruption, contact interruption.
    // A suppressed BPM-only reading still breaks continuity, as does contact loss.
    static String record(int[] state, int elapsed, byte[] packet) {
        int offset = rrOffset(packet);
        boolean gap = state[1] != 0;
        state[1] = 1;
        if (offset < 0)
            state[2] = 1;
        if (offset < 0 || elapsed <= state[0])
            return "rejected";
        int count = (packet.length - offset) / 2;
        boolean resumed = state[2] != 0 && state[0] >= 0;
        if (!resumed && count == 0 && elapsed - state[0] < 10000)
            return "suppressed";
        state[0] = elapsed;
        state[2] = 0;
        String row = elapsed + "," + bpm(packet);
        if (count == 0)
            return resumed ? row + ",resume" : row;
        state[1] = 0;
        row = row + (gap ? ",start," : ",rr,") + count;
        for (int i = offset; i < packet.length; i += 2) {
            row = row + "," + word(packet, i);
        }
        return row;
    }

    static void stream() {
        int[] state = new int[] {-10000, 1, 1};
        byte[] reading = new byte[] {16, 61, -32, 3};
        System.out.println(record(state, 0, reading));
        System.out.println(
            record(state, 900, new byte[] {24, 62, -1, -1, -64, 3, 0, 4}));
        System.out.println(record(state, 1000, new byte[] {4, 62}));
        System.out.println(record(state, 1900, reading));
        System.out.println(record(state, 1900, reading));
        System.out.println(record(state, 2900, reading));
        System.out.println(record(state, 12899, new byte[] {0, 63}));
        System.out.println(record(state, 12900, reading));
        System.out.println(record(state, 22900, new byte[] {0, 64}));
        System.out.println(record(state, 23000, reading));
        System.out.println(record(state, 23100, new byte[] {4, 64}));
        System.out.println(record(state, 23200, new byte[] {0, 66}));
        System.out.println(record(state, 23300, new byte[] {0, 67}));
        System.out.println(record(state, 23400, reading));
    }

    public static void main(String[] args) {
        System.out.println(decode(new byte[] {31, 4, 1, 52, 18, 0, 4, -64, 3, 64, 4}));
        System.out.println(decode(new byte[] {22, 60, 0, 4}));
        System.out.println(decode(new byte[] {8, 60, 0, 0}));
        System.out.println(decode(new byte[] {2, 60}));
        System.out.println(decode(new byte[] {0, -1}));
        System.out.println(decode(new byte[] {1, 0, 1}));
        System.out.println(decode(new byte[] {17, 44, 1, -1, -1}));
        System.out.println(decode(new byte[] {}));
        System.out.println(decode(new byte[] {0, 0}));
        System.out.println(decode(new byte[] {1, 45, 1}));
        System.out.println(decode(new byte[] {0}));
        System.out.println(decode(new byte[] {4, 60}));
        System.out.println(decode(new byte[] {32, 60}));
        System.out.println(decode(new byte[] {1, 60}));
        System.out.println(decode(new byte[] {8, 60, 1}));
        System.out.println(decode(new byte[] {24, 60, 1, 2}));
        System.out.println(decode(new byte[] {16, 60}));
        System.out.println(decode(new byte[] {16, 60, 0, 4, 1}));
        System.out.println(decode(new byte[] {0, 60, 0, 4}));
        // Exercise every flag byte, including reserved bits, with each prefix.
        for (int flags = 0; flags < 256; flags++) {
            for (int length = 1; length <= 10; length++) {
                byte[] packet = new byte[length];
                packet[0] = (byte) flags;
                if (length > 1)
                    packet[1] = 40;
                for (int i = 2; i < length; i++) {
                    packet[i] = (byte) (i - 1);
                }
                System.out.println(decode(packet));
            }
        }
        stream();
        System.out.println(battery(new byte[] {}));
        System.out.println(battery(new byte[] {50, 0}));
        for (int i = 0; i < 256; i++) {
            System.out.println(battery(new byte[] {(byte) i}));
        }
    }
}
