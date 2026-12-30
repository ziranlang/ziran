package main

import (
	"bytes"
	"fmt"
	"io"
	"strings"
)

func main() {
	// The destination guards and unused suffix must survive short reads.
	p := []byte("[....]")
	b := bytes.NewReader([]byte("abcde"))
	n, err := b.Read(p[1:3])
	fmt.Println(n, err == nil, string(p), b.Len(), b.Size())
	n, err = b.ReadAt(p[1:5], 4)
	fmt.Println(n, err.Error(), string(p), b.Len())
	pos, err := b.Seek(-3, 1)
	fmt.Println(pos, err != nil, b.Len())
	n, err = b.Read(p[1:5])
	fmt.Println(n, err == nil, string(p), b.Len())
	n, err = b.Read(p[1:5])
	fmt.Println(n, err.Error(), string(p))
	b.Reset([]byte("-ABCDE+"))
	fmt.Println(b.Len(), b.Size())

	s := strings.NewReader("012345")
	pos, err = s.Seek(-2, 2)
	fmt.Println(pos, err == nil, s.Len(), s.Size())
	n, err = s.ReadAt(p[1:5], 1)
	fmt.Println(n, err == nil, string(p), s.Len())
	n, err = s.Read(p[1:5])
	fmt.Println(n, err == nil, string(p), s.Len())
	n, err = s.Read(p[1:5])
	fmt.Println(n, err.Error(), string(p))
	s.Reset("xy")
	n, err = s.ReadAt(p[1:5], 0)
	fmt.Println(n, err.Error(), string(p), s.Len(), s.Size())

	section := io.NewSectionReader(b, 2, 3)
	outer, offset, size := section.Outer()
	n, err = outer.ReadAt(p[1:5], offset-1)
	fmt.Println(offset, size, section.Size(), n, err == nil, string(p))
	pos, err = section.Seek(1, 0)
	fmt.Println(pos, err == nil)
	n, err = section.ReadAt(p[1:5], 2)
	fmt.Println(n, err.Error(), string(p))
	// A failed seek and a positional read both leave the cursor at 1.
	pos, err = section.Seek(0, 3)
	fmt.Println(pos, err.Error())
	n, err = section.Read(p[1:5])
	fmt.Println(n, err == nil, string(p), b.Len())
	n, err = section.Read(p[1:5])
	fmt.Println(n, err.Error(), string(p))
	pos, err = section.Seek(-1, 2)
	fmt.Println(pos, err == nil)
	n, err = section.Read(p[1:2])
	fmt.Println(n, err == nil, string(p))

	// A short underlying ReaderAt still reports EOF with its final byte.
	short := io.NewSectionReader(s, 0, 4)
	pos, err = short.Seek(1, 1)
	fmt.Println(pos, err == nil)
	n, err = short.Read(p[1:5])
	fmt.Println(n, err.Error(), string(p), s.Len())
}
