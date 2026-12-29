package main

import (
	"fmt"
	"os"
)

func main() {
	f, e := os.CreateTemp("", "zx-descriptor-*.txt")
	if e != nil {
		panic(e)
	}
	name := f.Name()
	defer os.Remove(name)
	fmt.Println(f.Close() == nil)
	w, err := os.Create(name)
	n, ew := w.WriteString("abc")
	fmt.Println(err == nil, n, ew == nil, w.Sync() == nil, w.Close() == nil)
	a, ea := os.OpenFile(name, os.O_WRONLY|os.O_APPEND, 0600)
	n, ew = a.Write([]byte("d"))
	fmt.Println(ea == nil, n, ew == nil, a.Close() == nil)
	r, er := os.Open(name)
	b := make([]byte, 8)
	n, er = r.Read(b)
	fmt.Println(er == nil, n, string(b[:n]))
	other := os.NewFile(r.Fd(), "borrowed")
	info, ei := other.Stat()
	fmt.Println(ei == nil, info.Size(), other.Name(), r.Close() == nil)
}
