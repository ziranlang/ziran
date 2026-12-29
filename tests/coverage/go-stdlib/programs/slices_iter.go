package main

import (
	"fmt"
	"slices"
)

func desc(a, b int) int { return b - a }
func main() {
	a := []int{4, 9, 1, 8, 2}
	v := slices.Values(a)
	a[0] = 5
	for n := range v {
		fmt.Println(n)
		if n == 1 {
			break
		}
	}
	for i, n := range slices.All(a) {
		fmt.Println(i, n)
	}
	for i, n := range slices.Backward(a) {
		fmt.Println(i, n)
	}
	for chunk := range slices.Chunk(a, 2) {
		fmt.Println(len(chunk), cap(chunk), chunk[0])
	}
	b := slices.Collect(v)
	c := slices.AppendSeq([]int{-1}, v)
	d := slices.Sorted(v)
	e := slices.SortedFunc(v, desc)
	f := slices.SortedStableFunc(v, desc)
	fmt.Println(b[0], len(c), c[5], d[0], e[1], f[4], a[1])
	g := slices.Grow(a, 10)
	g[0] = 10
	fmt.Println(cap(g) >= 15, a[0], g[0])
	h := slices.Insert(g, 1, 3, 7)
	fmt.Println(len(h), h[1], h[2], h[3])
	k := slices.Replace(h, 1, 4, 6)
	fmt.Println(len(k), k[1], k[2], h[5])
}
