import java.time.Instant;
import java.time.ZoneOffset;
import java.time.temporal.IsoFields;
import java.util.Scanner;

class Dates {
    public static void main(String[] args) {
        var input = new Scanner(System.in);
        while (input.hasNextLong()) {
            var date = Instant.ofEpochSecond(input.nextLong()).atOffset(ZoneOffset.UTC);
            System.out.printf("%04d%02d%02d %d %04d%02d%d%n", date.getYear(),
                date.getMonthValue(), date.getDayOfMonth(), date.getDayOfYear(),
                date.get(IsoFields.WEEK_BASED_YEAR),
                date.get(IsoFields.WEEK_OF_WEEK_BASED_YEAR),
                date.getDayOfWeek().getValue());
        }
    }
}
