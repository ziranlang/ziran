package main

import (
	"fmt"
	"math"
)

func closeTo(a, b float64) bool { return math.Abs(a-b) < 1e-10 }
func main() {
	fmt.Println(closeTo(math.Acosh(math.Cosh(1.25)), 1.25), closeTo(math.Asinh(math.Sinh(-2)), -2), closeTo(math.Atanh(math.Tanh(0.5)), 0.5))
	fmt.Println(closeTo(math.Erf(math.Erfinv(0.8)), 0.8), closeTo(math.Erfc(math.Erfcinv(1.25)), 1.25))
	l, s := math.Lgamma(-0.5)
	fmt.Println(closeTo(l, 1.2655121234846454), s, closeTo(math.Gamma(5), 24))
	fmt.Println(closeTo(math.J0(1), 0.7651976865579666), closeTo(math.J1(1), 0.4400505857449335), closeTo(math.Jn(3, 1), 0.0195633539826684))
	fmt.Println(closeTo(math.Y0(1), 0.08825696421567696), closeTo(math.Y1(1), -0.7812128213002887), closeTo(math.Yn(2, 1), -1.6506826068162543))
	x, y := math.Sincos(0.75)
	fmt.Println(closeTo(x*x+y*y, 1), math.FMA(1.25, 4, -2), math.Remainder(7, 2))
}
