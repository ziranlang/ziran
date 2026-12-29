package main

import (
	"fmt"
	"path/filepath"
)

func main() {
	s := "/a/../b//./file.go"
	d, f := filepath.Split(s)
	fmt.Println(filepath.Clean(s), filepath.Base(s), filepath.Dir(s), filepath.Ext(s), filepath.IsAbs(s), filepath.Join("a", "..", "b", "c"), d, f)
	fmt.Println(filepath.Clean("../../a/.."), filepath.Base("/"), filepath.Dir("a"), filepath.Join("", ""))
}
