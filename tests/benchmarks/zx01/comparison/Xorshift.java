public class Xorshift {
    public static void main(String[] args) {
        int rounds = Integer.parseInt(args[1]);
        int x = 1, sum = 0;
        for (int i = 0; i < rounds; i++) {
            x = (x ^ (x << 7)) & 65535;
            x = (x ^ (x >>> 9)) & 65535;
            x = (x ^ (x << 8)) & 65535;
            sum = (sum + x + i) & 65535;
        }
        System.out.println(Integer.toHexString(65536 | x).substring(1)
            + Integer.toHexString(65536 | sum).substring(1));
    }
}
