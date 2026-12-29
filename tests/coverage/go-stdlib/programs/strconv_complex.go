package main

import (
	"fmt"
	"strconv"
)

func check(s string, bits int) {
	z, err := strconv.ParseComplex(s, bits)
	text := strconv.FormatComplex(z, 'x', -1, bits)
	if err != nil {
		fmt.Println(s, text, err.Error())
	} else {
		fmt.Println(s, text)
	}
}

func main() {
	for _, s := range []string{"1+NaNi", "NaN+NaNi", "1+-2i", "1++2i", "1--2i", "1-NaNi", "+NaNi", "-Infinity+Infi", "(-0-0i)", "0x1.ep-3+0x1p+2i", "1e-3-2e+4i", "1e500", "-1e500i", "(1e500-2i)", "2+1e500i", "-1e500+1e500i", "1e500+bad i", "1e500+2", "1e500++3i", "1e500+NaNi", "i", "()"} {
		check(s, 128)
	}
	check("(1e40-1.5i)", 64)
	check("-2-0x1p128i", 64)
}
