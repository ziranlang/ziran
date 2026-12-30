"""Read the declaration order of Android libcore enums used by the Java frontend."""
from pathlib import Path
import re
from zipfile import ZipFile

import reference

# android.jar sorts the fields of these enums. Android's sources preserve the
# declaration order used by ordinal(), arithmetic and temporal range tables.
ENUMS = ('java.math.RoundingMode java.time.DayOfWeek java.time.Month java.time.chrono.HijrahEra '
         'java.time.chrono.IsoEra java.time.chrono.MinguoEra java.time.chrono.ThaiBuddhistEra '
         'java.time.format.FormatStyle java.time.format.ResolverStyle java.time.format.SignStyle '
         'java.time.format.TextStyle java.time.temporal.ChronoField java.time.temporal.ChronoUnit '
         'java.util.concurrent.TimeUnit').split()


def check(archive):
    # Share the compiler's existing ordered table only where the pinned
    # Android sources independently establish the very same sequence.
    inventory = Path(__file__).resolve().parents[2] / 'java/enums.tsv'
    table = {owner: fields for owner, *fields in
             (line.split('\t') for line in inventory.read_text().splitlines())}
    rule = 'java.time.zone.ZoneOffsetTransitionRule'
    nested = rule + '.TimeDefinition'
    source = archive.read('src/' + rule.replace('.', '/') + '.java').decode()
    body = source.split('enum TimeDefinition {', 1)[1].split(';', 1)[0]
    names = re.findall(r'^        ([A-Z_]+),?$', body, re.MULTILINE)
    if not names or table.get(nested) != names:
        raise ValueError(f'Android source order differs from shared enum table for {nested}')
    for owner in ENUMS:
        source = archive.read('src/' + owner.replace('.', '/') + '.java').decode()
        names = re.findall(r'^    ([A-Z_]+)\s*[(,;]', source, re.MULTILINE)
        if not names or table.get(owner) != names:
            raise ValueError(f'Android source order differs from shared enum table for {owner}')


if __name__ == '__main__':
    if reference.sdk.sha256_of(reference.ARCHIVE) != reference.SHA256:
        raise ValueError('Android source pin mismatch')
    with ZipFile(reference.ARCHIVE) as sources:
        check(sources)
