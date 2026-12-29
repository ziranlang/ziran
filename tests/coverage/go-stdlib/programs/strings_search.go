package main

import (
	"fmt"
	"strings"
)

func main() {
	s := "abra cadabra"
	fmt.Println(strings.Compare("a", "b"), strings.Clone(s), strings.EqualFold("Go", "gO"))
	fmt.Println(strings.Index(s, "br"), strings.LastIndex(s, "br"), strings.IndexByte(s, 'c'), strings.LastIndexByte(s, 'a'), strings.IndexRune(s, 'd'))
	fmt.Println(strings.IndexAny(s, "rd"), strings.LastIndexAny(s, "bd"), strings.ContainsAny(s, "qz"), strings.ContainsRune(s, 'r'), strings.Count(s, "abra"))
	fmt.Println(strings.Index("éx", "x"), strings.Count("Go", ""))
}
