package main

import (
	"fmt"
	"math"
)

func main() {
	f, e := math.Frexp(-12)
	fmt.Println(f, e, math.Ldexp(f, e), math.Logb(12), math.Ilogb(0.125))
	i, r := math.Modf(-3.25)
	fmt.Println(i, r)
	fmt.Println(math.Float32bits(-1.5) == 3217031168, math.Float32frombits(1065353216), math.Float64bits(1) == 4607182418800017408, math.Float64frombits(4611686018427387904))
	fmt.Println(math.Nextafter(1, 2) > 1, math.Nextafter32(1, 0) < 1)
}
