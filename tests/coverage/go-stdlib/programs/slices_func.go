package main

import (
	"fmt"
	"slices"
)

func cmp(a, b int) int   { return a - b }
func same(a, b int) bool { return a == b }
func even(a int) bool    { return a%2 == 0 }
func main() {
	a := []int{4, 1, 1, 8, 2}
	b := []int{4, 1, 1, 8, 3}
	fmt.Println(slices.ContainsFunc(a, even), slices.IndexFunc(a, even), slices.EqualFunc(a, b, same), slices.CompareFunc(a, b, cmp), slices.MaxFunc(a, cmp), slices.MinFunc(a, cmp))
	fmt.Println(slices.IsSortedFunc(a, cmp))
	slices.SortFunc(a, cmp)
	slices.SortStableFunc(b, cmp)
	fmt.Println(a[0], b[2], slices.IsSortedFunc(a, cmp))
	i, ok := slices.BinarySearchFunc(a, 4, cmp)
	fmt.Println(i, ok)
	c := slices.CompactFunc(a, same)
	d := slices.DeleteFunc(b, even)
	fmt.Println(len(c), c[1], a[4], len(d), d[2], b[4])
}
