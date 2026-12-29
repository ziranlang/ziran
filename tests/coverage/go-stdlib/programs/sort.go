package main

import (
	"fmt"
	"sort"
)

func main() {
	a := []int{20, -1, 2, 2}
	b := []string{"z", "ab", "aa"}
	c := []float64{2.5, -1.2, 0.5}
	fmt.Println(sort.IntsAreSorted(a), sort.StringsAreSorted(b), sort.Float64sAreSorted(c))
	sort.Ints(a)
	sort.Strings(b)
	sort.Float64s(c)
	fmt.Println(a[0], a[3], b[0], c[1], sort.SearchInts(a, 2), sort.SearchStrings(b, "ac"), sort.SearchFloat64s(c, 9))
	fmt.Println(sort.IntsAreSorted(a), sort.StringsAreSorted(b), sort.Float64sAreSorted(c))
}
