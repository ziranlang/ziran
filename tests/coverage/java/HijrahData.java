import java.time.chrono.HijrahChronology;
import java.time.temporal.ChronoField;
class HijrahData {
    public static void main(String[] args) {
        var c = HijrahChronology.INSTANCE;
        var range = c.range(ChronoField.YEAR);
        int start = (int) range.getMinimum();
        System.out.println(
            start + " " + range.getMaximum() + " " + c.date(start, 1, 1).toEpochDay());
        for (int y = start; y <= range.getMaximum(); y++) {
            int mask = 0;
            for (int m = 1; m <= 12; m++)
                mask |= (c.date(y, m, 1).lengthOfMonth() - 29) << (m - 1);
            System.out.print(mask + ",");
        }
        System.out.println();
        for (var f : new ChronoField[] {ChronoField.DAY_OF_MONTH,
                 ChronoField.DAY_OF_YEAR, ChronoField.ERA, ChronoField.YEAR_OF_ERA})
            System.out.println(c.range(f));
    }
}
