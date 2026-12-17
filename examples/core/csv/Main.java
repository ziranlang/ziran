import ziran.Csv;

public class Main {
    public static void main(String[] args) {
        var rows = Csv.parse("city,region\n\"Lima, Peru\",PE", ",");
        System.out.println(rows[1][0]);
        System.out.println(Csv.format(rows, "|"));
    }
}
