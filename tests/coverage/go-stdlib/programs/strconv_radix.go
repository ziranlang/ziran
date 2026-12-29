package main

import (
	"fmt"
	"math"
	"strconv"
)

func show(v float64, bits int) {
	fmt.Println(strconv.FormatFloat(v, 'b', -1, bits), strconv.FormatFloat(v, 'x', -1, bits), string(strconv.AppendFloat([]byte("="), v, 'X', 3, bits)))
}
func caught()    { fmt.Println(recover().(string)) }
func badFloat()  { defer caught(); strconv.FormatFloat(1, 'b', 0, 16) }
func badAppend() { defer caught(); strconv.AppendFloat([]byte(""), 1, 'x', 0, 8) }
func badComplex() {
	defer caught()
	z, _ := strconv.ParseComplex("1+2i", 128)
	strconv.FormatComplex(z, 'x', -1, 32)
}
func main() {
	show(0, 64)
	show(math.Copysign(0, -1), 32)
	show(-12.75, 64)
	show(0.1, 32)
	show(0.1, 64)
	show(math.Ldexp(1, -149), 32)
	show(math.Ldexp(1, -1074), 64)
	show(math.Ldexp(1, 1023), 64)
	show(math.Inf(-1), 64)
	show(math.NaN(), 32)
	fmt.Println(strconv.FormatFloat(1.03125, 'x', 1, 64), strconv.FormatFloat(1.09375, 'x', 1, 64), strconv.FormatFloat(1.5, 'X', 0, 64))
	fmt.Println(strconv.FormatFloat(1.25, 'x', 16, 64), strconv.FormatFloat(1, 'q', -1, 64))
	z, err := strconv.ParseComplex("(1.5-2.25i)", 128)
	fmt.Println(err == nil, strconv.FormatComplex(z, 'x', -1, 128), strconv.FormatComplex(z, 'b', 0, 64))
	for i := 1; i <= 53; i++ {
		v := math.Ldexp(1.5, -1074+i)
		text := strconv.FormatFloat(v, 'x', -1, 64)
		parsed, problem := strconv.ParseFloat(text, 64)
		if problem != nil || parsed != v {
			panic(text)
		}
	}
	badComplex()
	badFloat()
	badAppend()
}
