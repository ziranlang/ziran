// Read the row count on stdin. Sort two columns together by a repeated key.
package main

import (
	"fmt"
	"sort"
)

type columns struct {
	Keys []int
	Rows []int
}

func (c columns) Len() int           { return len(c.Keys) }
func (c columns) Less(i, j int) bool { return c.Keys[i] < c.Keys[j] }
func (c columns) Swap(i, j int) {
	c.Keys[i], c.Keys[j] = c.Keys[j], c.Keys[i]
	c.Rows[i], c.Rows[j] = c.Rows[j], c.Rows[i]
}

func main() {
	var n int
	fmt.Scan(&n)
	c := columns{Keys: make([]int, n), Rows: make([]int, n)}
	for i := 0; i < n; i++ {
		c.Keys[i] = (i * 79) % 31
		c.Rows[i] = i
	}
	sort.Stable(c)
	checksum := 0
	for i := 0; i < n; i++ {
		if c.Keys[i] != (c.Rows[i]*79)%31 {
			panic("row detached from key")
		}
		if i > 0 && (c.Keys[i] < c.Keys[i-1] ||
			(c.Keys[i] == c.Keys[i-1] && c.Rows[i] <= c.Rows[i-1])) {
			panic("invalid stable ordering")
		}
		checksum = (checksum*31 + c.Rows[i]) % 1000003
	}
	fmt.Println(n, checksum)
}
