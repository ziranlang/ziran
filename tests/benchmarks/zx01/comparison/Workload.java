public class Workload {
    static int fib(int n) {
        if (n < 2) {
            return n;
        }
        return fib(n - 1) + fib(n - 2);
    }

    public static void main(String[] args) throws Exception {
        int kind = Integer.parseInt(args[0]);
        int rounds = Integer.parseInt(args[1]);
        int sum = 0;
        double total = 0;
        int[] values = new int[256];
        String text = "portable ZX01";
        if (kind == 0) {
            System.out.println("Hello, world!");
            return;
        }
        if (kind == 7) {
            int c;
            while ((c = System.in.read()) != -1) {
                sum = (sum + c) & 65535;
            }
        } else {
            for (int i = 0; i < rounds; i++) {
                if (kind == 1) {
                    sum = (sum + ((i * 17 + 3) & 65535)) & 65535;
                } else if (kind == 2) {
                    total += (i % 32) * 0.125;
                } else if (kind == 3) {
                    sum = (sum + (i % 3 == 0 ? i : 65536 - (i & 65535))) & 65535;
                } else if (kind == 4) {
                    sum = (sum + fib(10 + i % 3)) & 65535;
                } else if (kind == 5) {
                    for (int j = 0; j < 13; j++) {
                        sum = (sum + text.charAt(j)) & 65535;
                    }
                } else if (kind == 6) {
                    values[i % 256] = i & 65535;
                    sum = (sum + values[(i * 7) % 256]) & 65535;
                } else if (kind == 8) {
                    int[] p = new int[256];
                    for (int j = 0; j < 256; j++) {
                        p[j] = (i + j) & 65535;
                    }
                    for (int j = 0; j < 256; j++) {
                        sum = (sum + p[j]) & 65535;
                    }
                }
            }
        }
        System.out.println(kind == 2 ? (int) (total * 8) : sum);
    }
}
