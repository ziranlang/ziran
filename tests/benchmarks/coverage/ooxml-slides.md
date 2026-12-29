# PowerPoint relationship lookup

Run `python3 -B tests/benchmarks/coverage/ooxml_slides.py` on Linux. The benchmark
builds the [previous reader](https://git.waozi.xyz/ziran/ziran/commit/7959c8a48b7eb12345c58df5d9129561319135c1)
and the working reader with the same C99 compiler, ZIP index and XML parser.
Only the relationship lookup differs. Each stored ZIP contains one text shape
per slide. The slide list reverses the relationship order. Both readers must
return every page in order and reject a repeated ID even when all slides resolve.

Median CPU time per deck on Omega across nine alternating pairs, including
extraction, the Python call, result comparison and freeing the text, excluding
fixture generation and file I/O.

| Slides | Previous | Indexed | Ratio |
| ---: | ---: | ---: | ---: |
| 2 | 7.7 µs | 7.5 µs | 1.03× |
| 128 | 253.6 µs | 223.8 µs | 1.13× |
| 1,020 | 3,523.5 µs | 1,886.4 µs | 1.87× |

The small case varied by a fraction of a microsecond between runs. These
measurements cover native text extraction only. They exclude rendering and
slide layout.
