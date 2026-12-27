# LÖVE physics and Lua lookups on 27 December 2026

The extra timer reads in [the phase runner](../../love/render_phases.py) split each case into five parts. Both players ran the full game harness and validated all 24 cases in four alternating pairs. These are the per-phase medians of 20 samples in milliseconds. The page scores come from separate uninstrumented runs.

| Platform | Work | Player | Construct | First step | Later steps | Check | Destroy |
| --- | --- | --- | ---: | ---: | ---: | ---: | ---: |
| Web | Rigid bodies | LÖVE | 0.0500 | 0.0100 | 0.4775 | 0.0050 | 0.0100 |
| Web | Rigid bodies | Ziran | 0.4100 | 0.0100 | 0.8375 | 0.2925 | 0.0050 |
| Web | Contact detection | LÖVE | 0.0400 | 0.0050 | 0.1400 | 0.0000 | 0.0050 |
| Web | Contact detection | Ziran | 0.1950 | 0.0125 | 0.2300 | 0.0050 | 0.0050 |
| Linux | Rigid bodies | LÖVE | 0.0212 | 0.0092 | 0.7423 | 0.0007 | 0.0028 |
| Linux | Rigid bodies | Ziran | 0.1355 | 0.0032 | 0.2212 | 0.0822 | 0.0019 |
| Linux | Contact detection | LÖVE | 0.0191 | 0.0062 | 0.1949 | 0.0000 | 0.0028 |
| Linux | Contact detection | Ziran | 0.0953 | 0.0046 | 0.0965 | 0.0015 | 0.0018 |

The rigid body test makes 119 later steps and checks positions for 32 bodies. The sensor test makes 59 later steps and reads a single contact count. On the web, creating the moving objects and checking their final positions already took longer than all the stock phases combined. On Linux, the faster physics steps compensated for the cost of those calls.

[Web samples](web-physics-first.json) · [Web inputs](web-physics-first-inputs.json) · [Linux samples](linux-physics-first.json) · [Linux inputs](linux-physics-first-inputs.json)

## Rejected Lua lookup changes

[Raw CPU times](lookups.json) come from [dependent lookups](../../lua/tables.lua) on Linux. The table shows the median nanoseconds per iteration for eight rounds of 500,009 iterations. The first participant rotated between rounds. All variants passed the mutation and result assertions. The slots variant tested the numeric key before computing string state and probed the first hash slot directly for nonnegative 32-bit keys. The combined variant also checked the first named field separately before the remaining collision probes. Both were compiled from in-memory changes. Neither delivered a consistent improvement, so neither was applied.

| Build | Dense | Named | Mixed | Nested | Update |
| --- | ---: | ---: | ---: | ---: | ---: |
| LuaJIT | 2.52 | 2.72 | 5.00 | 2.48 | 2.54 |
| base | 5.78 | 14.40 | 15.50 | 8.12 | 17.09 |
| slots | 6.42 | 14.96 | 15.53 | 8.26 | 17.11 |
| both | 6.53 | 15.37 | 15.85 | 8.11 | 17.12 |

Job `b4f885f99a7bf88866d361bbdc6a2457c3a9` ran on shared Omega. All 2,829 monitored source files were stable for each phase capture. These timings identify costs in the tested workloads. They do not predict frame rates on other devices.
