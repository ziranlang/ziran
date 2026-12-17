import ziran.Time;

public class Main {
    public static void main(String[] args) {
        int day = Time.dayOrdinal(20240228);
        System.out.println(Time.calendarDate(day + 1));
        System.out.println(Time.calendarDate(day + 2));
    }
}
