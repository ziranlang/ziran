package main

import (
	"fmt"
	"strings"
)

func main() {
	s := strings.TrimSpace("  Go library\n")
	fmt.Println(strings.ToUpper(s), strings.ToLower(s), strings.Contains(s, "lib"), strings.HasPrefix(s, "Go"), strings.HasSuffix(s, "y"))
	fmt.Println(strings.Join(strings.Split("a,b,,d", ","), "/"), strings.Repeat("zx", 3), strings.ReplaceAll("ababa", "ab", "X"))
}
