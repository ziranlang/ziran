package main

import (
	"fmt"
	"sort"
)

type ranks struct{ Values []int }

func (r ranks) Len() int           { return len(r.Values) }
func (r ranks) Less(i, j int) bool { return r.Values[i]%10 < r.Values[j]%10 }
func (r ranks) Swap(i, j int) {
	v := r.Values[i]
	r.Values[i] = r.Values[j]
	r.Values[j] = v
}

func main() {
	r := ranks{Values: []int{23, 11, 13, 42, 21}}
	fmt.Println(sort.IsSorted(r))
	sort.Stable(r)
	fmt.Println(sort.IsSorted(r), r.Values[0], r.Values[1], r.Values[2], r.Values[3], r.Values[4])
	sort.Stable(sort.Reverse(r))
	fmt.Println(r.Values[0], r.Values[1], r.Values[2], r.Values[3], r.Values[4])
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
