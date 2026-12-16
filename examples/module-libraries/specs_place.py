"""Read the real host time-zone table with an explicit deterministic TZ input."""

CASES = {
    'place/place': [
        ('place = m.zonePlace()', None),
        ('place.zone', 'Europe/London'),
        ('place.latitude', 51.50833333333333),
        ('place.longitude', -0.12527777777777777),
    ],
}
