package main

import (
	"fmt"
	"sort"
)

func main() {
	a := make([]int, 2048)
	for i := 0; i < len(a); i++ {
		a[i] = i
	}
	sort.SliceStable(a, func(i, j int) bool { return (a[i]*79)%31 < (a[j]*79)%31 })
	n := 0
	for _, v := range a {
		n = (n*31 + v) % 1000003
	}
	fmt.Println(a[0], a[2047], n)
}
