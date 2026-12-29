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

// Only the odd positions belong to the view. The keys never move, and the
// order of the row IDs distinguishes equal keys after a stable sort.
type rowView struct {
	Keys  []int
	Slots []int
	// Size, Len calls and Swap calls are shared with the caller and Reverse.
	Stats []int
}

func (v rowView) Len() int {
	v.Stats[1]++
	return v.Stats[0]
}
func (v rowView) Less(i, j int) bool {
	return v.Keys[v.Slots[2*i+1]] < v.Keys[v.Slots[2*j+1]]
}
func (v rowView) Swap(i, j int) {
	v.Stats[2]++
	a, b := 2*i+1, 2*j+1
	v.Slots[a], v.Slots[b] = v.Slots[b], v.Slots[a]
}

func (v rowView) report(ordered bool) {
	fmt.Println(ordered, v.Stats[1], v.Stats[2] > 0)
	for _, slot := range v.Slots {
		fmt.Println(slot)
	}
}

func checkView() {
	v := rowView{
		Stats: make([]int, 3),
		Keys:  []int{2, 1, 2, 0, 1, 0},
		Slots: []int{-1, 4, -2, 2, -3, 5, -4, 1, -5, 0, -6, 3, -7},
	}
	reverse := sort.Reverse(v)
	sort.Stable(reverse)
	v.Stats[0] = 1
	sort.Sort(v)
	fmt.Println(v.Stats[1], v.Stats[2])
	// Change the logical length after wrapping, without changing the backing array.
	v.Stats[0] = 2
	sort.Sort(reverse)
	fmt.Println(v.Stats[1], v.Stats[2], v.Slots[1], v.Slots[3])
	v.Stats[0] = 6
	fmt.Println(sort.IsSorted(v))
	v.Stats[2] = 0
	sort.Stable(v)
	v.report(sort.IsSorted(v))
	v.Stats[2] = 0
	sort.Stable(reverse)
	v.report(sort.IsSorted(reverse))
}

func main() {
	checkView()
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
