package main

import (
	"fmt"
	"math"
)

func main() {
	fmt.Println(math.Abs(-7), math.Floor(-1.2), math.Ceil(1.2), math.Trunc(-1.8), math.Sqrt(81), math.Min(-2, 3), math.Max(-4, 2), math.Pow(2, 5), math.Hypot(3, 4))
	fmt.Println(math.Sin(1) > 0.84, math.Cos(1) < 0.55, math.Tan(1) > 1.5, math.Exp(1) > 2.7, math.Log(3) > 1, math.Log2(16), math.Log10(100), math.Atan2(1, -1) > 2)
}
