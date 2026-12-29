package main

import (
	"fmt"
	"sort"
)

func main() {
	a := []int{4, 9, 1, 8, 2}
	less := func(i, j int) bool { return a[i] < a[j] }
	fmt.Println(sort.SliceIsSorted(a, less))
	sort.Slice(a, less)
	fmt.Println(a[0], a[4], sort.SliceIsSorted(a, less))
	i := sort.Search(len(a), func(i int) bool { return a[i] >= 3 })
	j, ok := sort.Find(len(a), func(i int) int { return 8 - a[i] })
	fmt.Println(i, j, ok)
	sort.SliceStable(a, func(i, j int) bool { return a[i] > a[j] })
	fmt.Println(a[0])
	s := sort.IntSlice(a)
	fmt.Println(sort.IsSorted(s))
	sort.Stable(s)
	fmt.Println(a[0], sort.IsSorted(s))
	sort.Sort(sort.Reverse(s))
	fmt.Println(a[0], a[4])
}
