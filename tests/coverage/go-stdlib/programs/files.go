package main

import (
	"fmt"
	"os"
	"path/filepath"
	"time"
)

func main() {
	d, e := os.MkdirTemp("", "zx-go-*")
	if e != nil {
		panic(e)
	}
	defer os.RemoveAll(d)
	p := d + "/one"
	fmt.Println(os.Mkdir(p, 0700) == nil, os.IsExist(os.Mkdir(p, 0700)), os.MkdirAll(p+"/a/b", 0700) == nil)
	file := p + "/a/b/msg"
	fmt.Println(os.WriteFile(file, []byte{65, 0, 255, 66}, 0600) == nil)
	v, er := os.ReadFile(file)
	fmt.Println(er == nil, len(v), v[0], v[1], v[2], v[3])
	fmt.Println(os.Chmod(file, 0600) == nil, os.Chown(file, -1, -1) == nil, os.Truncate(file, 2) == nil)
	t := time.Unix(1000000000, 0)
	fmt.Println(os.Chtimes(file, t, t) == nil)
	fmt.Println(os.Link(file, p+"/hard") == nil, os.Symlink("hard", p+"/soft") == nil, os.Lchown(p+"/soft", -1, -1) == nil)
	target, err := os.Readlink(p + "/soft")
	real, re := filepath.EvalSymlinks(p + "/soft")
	fmt.Println(target, err == nil, real == p+"/hard", re == nil)
	x, ex := os.Stat(p + "/soft")
	y, ey := os.Lstat(p + "/soft")
	z, ez := os.Stat(file)
	fmt.Println(ex == nil, ey == nil, ez == nil, os.SameFile(x, z), os.SameFile(y, z), x.Size(), x.ModTime().Unix())
	items, ie := os.ReadDir(p)
	fmt.Println(ie == nil, len(items), items[0].Name(), items[0].IsDir(), items[1].Name(), items[2].Name())
	paths, pe := filepath.Glob(p + "/*a*")
	fmt.Println(pe == nil, len(paths), paths[0] == p+"/a", paths[1] == p+"/hard")
	walk := filepath.Walk(p, func(path string, i os.FileInfo, err error) error { fmt.Println(i.Name(), i.IsDir()); return err })
	walkd := filepath.WalkDir(p, func(path string, i os.DirEntry, err error) error { fmt.Println(i.Name(), i.IsDir()); return err })
	fmt.Println(walk == nil, walkd == nil)
	wd, we := os.Getwd()
	fmt.Println(we == nil, os.Chdir(p) == nil, os.Rename("soft", "other") == nil, os.Remove("other") == nil, os.IsNotExist(os.Remove("other")), os.Chdir(wd) == nil)
	fmt.Println(os.IsPermission(os.NewSyscallError("open", os.ErrPermission)), os.IsTimeout(os.ErrDeadlineExceeded), os.IsTimeout(os.ErrNotExist))
	fmt.Println(os.RemoveAll(p) == nil, os.RemoveAll(p) == nil)
}
