public class Main {
    public static void main(String[] args) {
        int[] values = {2, 3, 5};
        String[] letters = {"a", "b"};
        int sum = 0;
        for (int value : values) {
            sum += value;
        }
        System.out.println("sum: " + sum);
        System.out.println("count: " + letters.length);
    }
}
