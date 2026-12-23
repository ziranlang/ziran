public class Lines {
  static int[] data = {1, 2, 3};

  static int pick(int i) {
    if (i > 2) {
      throw new RuntimeException("bad " + i);
    }
    return data[i];
  }

  public static void main(String[] args) {
    int sum = 0;
    for (int i = 0; i < 5; i++) {
      sum += pick(i);
    }
    System.out.println(sum);
  }
}
