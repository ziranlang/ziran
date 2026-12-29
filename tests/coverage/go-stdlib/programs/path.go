package main

import (
	"fmt"
	"path"
)

func main() {
	s := "/a/../b//./file.go"
	d, f := path.Split(s)
	fmt.Println(path.Clean(s), path.Base(s), path.Dir(s), path.Ext(s), path.IsAbs(s), path.Join("a", "..", "b", "c"), d, f)
	fmt.Println(path.Clean("../../a/.."), path.Base("/"), path.Dir("a"), path.Join("", ""))
}
