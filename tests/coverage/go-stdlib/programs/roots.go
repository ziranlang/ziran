package main

import (
	"fmt"
	"os"
)

func main() {
	d, e := os.MkdirTemp("", "zx-roots-")
	if e != nil {
		panic(e)
	}
	defer os.RemoveAll(d)
	s := d + "/source"
	t := d + "/copy"
	fmt.Println(os.MkdirAll(s+"/sub", 0700) == nil, os.WriteFile(s+"/sub/data", []byte("copied"), 0600) == nil)
	fs := os.DirFS(s)
	f, fe := fs.Open("sub/data")
	fmt.Println(fe == nil, f.Close() == nil, os.CopyFS(t, fs) == nil, os.CopyFS(t, fs) != nil)
	root, re := os.OpenRoot(t)
	fmt.Println(re == nil, root.Name() == t)
	file, oe := root.Open("sub/data")
	buf := make([]byte, 12)
	n, er := file.Read(buf)
	fmt.Println(oe == nil, n, er == nil, string(buf[:n]), file.Close() == nil, root.Close() == nil)
	x, xe := os.OpenInRoot(t, "sub/data")
	fmt.Println(xe == nil, x.Close() == nil)
	fmt.Println(os.Symlink("../source/sub/data", t+"/outside") == nil)
	bad, be := os.OpenInRoot(t, "outside")
	fmt.Println(bad == nil, be != nil)
}
