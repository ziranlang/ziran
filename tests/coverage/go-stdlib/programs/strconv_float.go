package main

import (
	"fmt"
	"strconv"
)

func main() {
	a, e := strconv.ParseFloat("-1.25e2", 64)
	fmt.Println(a, e == nil, strconv.FormatFloat(a, 'f', 2, 64))
	b, f := strconv.ParseFloat("0x1.8p2", 32)
	fmt.Println(b, f == nil, string(strconv.AppendFloat([]byte("+"), b, 'e', 3, 32)))
	z, g := strconv.ParseComplex("(1.5-2.25i)", 128)
	fmt.Println(real(z), imag(z), g == nil, strconv.FormatComplex(z, 'g', -1, 128))
	d, h := strconv.ParseFloat(" 5", 64)
	fmt.Println(d, h.Error())
}
