package main

import (
	"fmt"
	"math"
)

func main() {
	fmt.Println(math.Round(-1.5), math.RoundToEven(2.5), math.RoundToEven(3.5), math.Mod(-7, 3), math.Dim(1, 2), math.Dim(7, 4), math.Exp2(5), math.Pow10(3))
	fmt.Println(math.Asin(0.5) > 0.5, math.Acos(0.5) > 1, math.Atan(1) > 0.78, math.Cbrt(27) > 2.99, math.Expm1(1) > 1.7, math.Log1p(1) > 0.69)
	fmt.Println(math.IsNaN(math.NaN()), math.IsInf(math.Inf(-1), -1), math.IsInf(math.Inf(1), -1), math.Signbit(-2), math.Copysign(3, -1))
}
