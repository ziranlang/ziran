package main

import (
	"cmp"
	"fmt"
)

func main() {
	fmt.Println(cmp.Compare(5, 3), cmp.Compare("a", "a"), cmp.Less("aa", "ab"), cmp.Or(0, 0, -4, 2), cmp.Or("", "Go", "zx"))
}
