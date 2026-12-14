-- Entry-evaluation start marker for the Shovey full-application benchmark.
-- The scratch main.lua requires this file before the unmodified original
-- entry, so the harness can measure entry evaluation separately from the
-- interval between entry completion and the first completed draw.

BENCH_BOOT = {
  t0 = love.timer.getTime(),
  clock = os.clock(),
}

print("BENCH\tBOOT")
pcall(function() io.stdout:flush() end)
