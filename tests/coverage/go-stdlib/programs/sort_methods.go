package main

import (
	"fmt"
	"math"
	"sort"
)

func main() {
	data := []int{99, 7, -3, 2, 2, 88}
	ints := sort.IntSlice(data[1:5])
	fmt.Println(ints.Len(), ints.Less(1, 0), ints.Less(2, 3))
	ints.Swap(0, 1)
	fmt.Println(data[1], data[2])
	ints.Sort()
	fmt.Println(data[0], data[1], data[4], data[5], ints.Search(2), ints.Search(3), ints.Search(8))

	floats := sort.Float64Slice([]float64{2.5, math.NaN(), -1.5, 2.5})
	fmt.Println(floats.Len(), floats.Less(1, 0), floats.Less(0, 1))
	floats.Swap(0, 1)
	fmt.Println(math.IsNaN(floats[0]), floats[1])
	floats.Sort()
	fmt.Println(math.IsNaN(floats[0]), floats[1], floats.Search(2.5), floats.Search(math.NaN()), sort.SearchFloat64s(floats, math.NaN()))

	words := sort.StringSlice([]string{"z", "a", "b", "a"})
	fmt.Println(words.Len(), words.Less(1, 0), words.Less(1, 3))
	words.Swap(0, 1)
	fmt.Println(words[0], words[1])
	words.Sort()
	fmt.Println(words[0], words[3], words.Search("a"), words.Search("c"), words.Search("zz"))
}
