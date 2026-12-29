package main

import (
	"fmt"
	"slices"
)

func main() {
	a := []int{8, 3, 3, 2, 5}
	b := slices.Clone(a)
	fmt.Println(slices.Equal(a, b), slices.Min(a), slices.Max(a), slices.Index(a, 3), slices.Contains(a, 4), slices.IsSorted(a))
	slices.Sort(b)
	fmt.Println(a[0], b[0], slices.Compare(a, b), slices.IsSorted(b))
	i, ok := slices.BinarySearch(b, 3)
	j, no := slices.BinarySearch(b, 4)
	fmt.Println(i, ok, j, no)
	slices.Reverse(b)
	fmt.Println(b[0], b[4])
	c := slices.Compact(b)
	fmt.Println(len(c), c[2], c[3], b[4])
	d := slices.Clip(c[:2])
	fmt.Println(cap(d))
	e := slices.Delete(a, 1, 3)
	fmt.Println(len(e), e[1], a[4])
	f := slices.Concat(d, e)
	g := slices.Repeat(d, 2)
	fmt.Println(len(f), f[2], len(g), g[3])
}
