// Use the same inputs on both platform profiles, including negative fractions
// and local values whose default state differs between the two libraries.
public class ProfileDifferences {
    public static void main(String[] args) {
        System.out.println(java.time.Duration.ofSeconds(-1, 999999999).toMillis());
        System.out.println(java.time.Duration.ofSeconds(-1, 900000000).toMillis());
        System.out.println(java.time.Duration.parse("PT-0.001S").toNanos());
        System.out.println(java.time.Duration.parse("-PT-0.001S").toNanos());
        System.out.println(java.time.Duration.parse("PT-2.001S").toNanos());
        var a = java.time.Instant.ofEpochSecond(-1, 999999999);
        var b = java.time.Instant.ofEpochSecond(0, 1);
        System.out.println(a.until(b, java.time.temporal.ChronoUnit.MILLIS));
        System.out.println(b.until(a, java.time.temporal.ChronoUnit.MILLIS));
        System.out.println(a.until(b, java.time.temporal.ChronoUnit.NANOS));
        var zone = new java.util.SimpleTimeZone(
            -18000000, "Eastern", 2, 2, 1, 7200000, 10, 1, 1, 7200000);
        System.out.println(zone.hashCode());
        System.out.println(new java.util.SimpleTimeZone(3600000, "Fixed").hashCode());
        byte[] buffer = new byte[5];
        System.out.println(new java.net.DatagramPacket(buffer, 4).getPort());
        System.out.println(new java.net.DatagramPacket(buffer, 1, 3).getPort());
        var cause = new org.xml.sax.SAXException("root");
        var wrapped = new org.xml.sax.SAXException(cause);
        System.out.println(wrapped.getMessage());
        System.out.println(wrapped.getException() == cause);
        var parse = new org.xml.sax.SAXParseException(
            "bad", new org.xml.sax.helpers.LocatorImpl(), cause);
        System.out.println(parse.getCause() == cause);
        System.out.println(parse.getException() == cause);
        System.out.println(java.time.Month.JANUARY.ordinal());
        System.out.println(java.time.DayOfWeek.MONDAY.ordinal());
        System.out.println(java.time.temporal.ChronoField.NANO_OF_SECOND.ordinal());
        System.out.println(
            java.time.zone.ZoneOffsetTransitionRule.TimeDefinition.UTC.ordinal());
    }
}
