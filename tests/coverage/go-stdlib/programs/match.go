package main

import (
	"fmt"
	"path"
	"path/filepath"
)

func main() {
	ok, e := path.Match("src/[a-z]*.go", "src/main.go")
	no, err := path.Match("*", "dir/a")
	bad, syntax := path.Match("x[", "foo")
	fmt.Println(ok, e == nil, no, err == nil, bad, syntax.Error())
	m, q := filepath.Match("[^a-c]?\\*", "zé*")
	fmt.Println(m, q == nil)
	r, re := filepath.Rel("/a/b/c", "/a/d/file")
	fmt.Println(r, re == nil, filepath.IsLocal("a/../b"), filepath.IsLocal("../b"))
	f, fe := filepath.Localize("a/b")
	_, invalid := filepath.Localize("a/../b")
	fmt.Println(f, fe == nil, invalid != nil)
	list := filepath.SplitList("a::b")
	fmt.Println(len(list), list[2], filepath.HasPrefix("abc", "ab"), filepath.VolumeName("/root") == "", filepath.ToSlash("a/b"), filepath.FromSlash("a/b"))
}
