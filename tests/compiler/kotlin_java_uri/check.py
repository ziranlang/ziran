"""Compare local URI parsing with Kotlin/JVM using the already built compiler."""

import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from kotlin_uri import compare

if __name__ == '__main__':
    compare(Path(__file__).resolve().with_name('Authority.kt'))
