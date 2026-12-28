import java.util.concurrent.TimeUnit;

/** Check the Android SDK declaration order independently of the JDK order. */
public final class TimeUnitProbe {
    public static void main(String[] args) {
        System.out.println("0:"
            + (TimeUnit.DAYS.ordinal() == 0 && "DAYS".equals(TimeUnit.DAYS.name())));
        System.out.println("1:"
            + (TimeUnit.HOURS.ordinal() == 1 && "HOURS".equals(TimeUnit.HOURS.name())));
        System.out.println("2:"
            + (TimeUnit.MICROSECONDS.ordinal() == 2
                && "MICROSECONDS".equals(TimeUnit.MICROSECONDS.name())));
        System.out.println("3:"
            + (TimeUnit.MILLISECONDS.ordinal() == 3
                && "MILLISECONDS".equals(TimeUnit.MILLISECONDS.name())));
        System.out.println("4:"
            + (TimeUnit.MINUTES.ordinal() == 4
                && "MINUTES".equals(TimeUnit.MINUTES.name())));
        System.out.println("5:"
            + (TimeUnit.NANOSECONDS.ordinal() == 5
                && "NANOSECONDS".equals(TimeUnit.NANOSECONDS.name())));
        System.out.println("6:"
            + (TimeUnit.SECONDS.ordinal() == 6
                && "SECONDS".equals(TimeUnit.SECONDS.name())));
        System.out.println("7:"
            + (TimeUnit.values() != TimeUnit.values() && TimeUnit.values().length == 7
                && TimeUnit.values()[0] == TimeUnit.DAYS
                && TimeUnit.values()[1] == TimeUnit.HOURS
                && TimeUnit.values()[2] == TimeUnit.MICROSECONDS
                && TimeUnit.values()[3] == TimeUnit.MILLISECONDS
                && TimeUnit.values()[4] == TimeUnit.MINUTES
                && TimeUnit.values()[5] == TimeUnit.NANOSECONDS
                && TimeUnit.values()[6] == TimeUnit.SECONDS));
        System.out.println("8:"
            + (TimeUnit.valueOf("DAYS") == TimeUnit.DAYS
                && TimeUnit.valueOf("HOURS") == TimeUnit.HOURS
                && TimeUnit.valueOf("MICROSECONDS") == TimeUnit.MICROSECONDS
                && TimeUnit.valueOf("MILLISECONDS") == TimeUnit.MILLISECONDS
                && TimeUnit.valueOf("MINUTES") == TimeUnit.MINUTES
                && TimeUnit.valueOf("NANOSECONDS") == TimeUnit.NANOSECONDS
                && TimeUnit.valueOf("SECONDS") == TimeUnit.SECONDS));
    }
}
