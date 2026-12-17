local stats = require("statistics.samples")

local samples = table.array(1, 2, 3)
stats.appendSample(samples, 9, 3)
print(samples[1])
print(stats.average100(samples))
