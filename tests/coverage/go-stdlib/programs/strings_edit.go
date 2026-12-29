package main

import (
	"fmt"
	"strings"
)

func main() {
	s := "--A:B:C--"
	fmt.Println(strings.Trim(s, "-"), strings.TrimLeft(s, "-"), strings.TrimRight(s, "-"), strings.TrimPrefix(s, "--A"), strings.TrimSuffix(s, "C--"))
	a, b, ok := strings.Cut(s, ":")
	c, d, last := strings.CutLast(s, ":")
	fmt.Println(a, b, ok, c, d, last)
	p, found := strings.CutPrefix(s, "--")
	q, absent := strings.CutSuffix(s, "x")
	fmt.Println(p, found, q, absent)
	fmt.Println(strings.Replace(s, ":", "/", 1), strings.ToTitle("go"))
	fmt.Println(strings.Join(strings.Fields("  one\ttwo\nthree "), "/"), strings.Join(strings.SplitN(s, ":", 2), "#"), strings.Join(strings.SplitAfter(s, ":"), "#"), strings.Join(strings.SplitAfterN(s, ":", 2), "#"))
}
