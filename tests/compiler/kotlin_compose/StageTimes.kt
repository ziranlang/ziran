import java.time.*
import java.time.format.DateTimeFormatter
import java.time.format.ResolverStyle
import java.util.Locale
import java.time.format.TextStyle

fun main() {
    val zone = ZoneId.of("America/New_York")
    val first = Instant.parse("2025-11-02T05:15:00Z").toEpochMilli()
    val local = Instant.ofEpochMilli(first).atZone(zone).toLocalDateTime()
    val date = DateTimeFormatter.ofPattern("dd. MM. uuuu H:mm", Locale.ROOT).withResolverStyle(ResolverStyle.STRICT)
    check(local == LocalDateTime.parse("02. 11. 2025 1:15", date))
    val offsets = zone.rules.getValidOffsets(local)
    check(offsets.size == 2)
    check(local.toInstant(offsets[0]).toEpochMilli() == first)
    check(local.toInstant(offsets[1]).toEpochMilli() == first + 3600000)
    check(zone.rules.getValidOffsets(LocalDateTime.parse("09. 03. 2025 2:15", date)).isEmpty())
    check(runCatching { LocalDateTime.parse("29. 02. 2025 2:15", date) }.isFailure)
    check(DateTimeFormatter.ofPattern("uuuuMMdd-HHmmss").withZone(ZoneOffset.UTC).format(Instant.ofEpochMilli(first)) == "20251102-051500")
    check(runCatching { ZoneId.of("") }.isFailure)
    val lordHowe = ZoneId.of("Australia/Lord_Howe")
    val half = LocalDateTime.parse("07. 04. 2024 1:45", date)
    val pair = lordHowe.rules.getValidOffsets(half)
    check(pair.size == 2)
    check(half.toInstant(pair[1]).toEpochMilli() - half.toInstant(pair[0]).toEpochMilli() == 1800000L)
    check(ZoneId.of("Pacific/Apia").rules.getValidOffsets(LocalDateTime.parse("30. 12. 2011 0:00", date)).isEmpty())
    val monday = LocalDateTime.parse("03. 11. 2025 0:00", date)
    check(DayOfWeek.of(1).getDisplayName(TextStyle.FULL, Locale.getDefault()) == DateTimeFormatter.ofPattern("EEEE").format(monday))
    check(LocalDateTime.parse("29. 02. 2024 0:00", date).dayOfMonth == 29)
    check(DateTimeFormatter.ofPattern("uuuuMMdd-HHmmss").withZone(ZoneOffset.UTC).format(Instant.ofEpochMilli(-1)) == "19691231-235959")
    println("Time zones passed")
}
