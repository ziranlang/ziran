-- The native consumer also writes through the module's rawset export.
rawset(_G, "isolated", (isolated or 0) + 1)
