# Check control

## Costs

Costs are to be measured on Alpha's physical host only, per the owner's rule,
and recorded in `bench/results/` with the host named. Nothing has been timed
yet. Procedure once Alpha is available:

1. Pick a release-sized program (for example a std-heavy bundle) and build it
   with `--quickest`, the default, and `--thorough`.
2. Run eleven interleaved samples per mode on the same host, collect wall
   time for the `zi2zx` lowering/optimization phase and the `zx2native`
   encoding phase separately (`ZIRAN_PROFILE` records both), and compare the
   medians.
3. Exclude anomalies with the symmetric 1.5xIQR rule and keep the raw
   samples.

Until those runs exist, do not quote cost numbers anywhere: only the
inventory above is stated.
