from binding import preprocess

print(preprocess("#define WIDTH 8\n#if WIDTH == 8\n.byte WIDTH\n#endif"))
