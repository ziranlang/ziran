package main

import (
	"bytes"
	"fmt"
)

func main() {
	s := []byte("-a:é:b-")
	sep := []byte(":")
	fmt.Println(bytes.EqualFold(s, []byte("-A:é:B-")), bytes.IndexAny(s, "éz"), bytes.LastIndexAny(s, "ab"), bytes.ContainsAny(s, "xyz"), bytes.ContainsRune(s, 'é'), bytes.IndexRune(s, 'b'))
	fmt.Println(string(bytes.Trim(s, "-")), string(bytes.TrimLeft(s, "-")), string(bytes.TrimRight(s, "-")), string(bytes.ToTitle(s)))
	a, b, ok := bytes.Cut(s, sep)
	c, d, last := bytes.CutLast(s, sep)
	p, first := bytes.CutPrefix(s, []byte("-"))
	q, end := bytes.CutSuffix(s, sep)
	fmt.Println(string(a), string(b), ok, string(c), string(d), last, string(p), first, string(q), end)
	r := bytes.Runes(s)
	fmt.Println(len(r), r[3], string(bytes.Replace(s, sep, []byte("!"), 1)))
	f := bytes.Fields([]byte(" a b  c"))
	fmt.Println(string(bytes.Join(f, sep)))
	x := bytes.Split(s, sep)
	y := bytes.SplitN(s, sep, 2)
	z := bytes.SplitAfter(s, sep)
	t := bytes.SplitAfterN(s, sep, 2)
	fmt.Println(len(x), string(x[1]), string(y[1]), string(z[1]), string(t[0]))
	x[0][1] = 'Z'
	fmt.Println(string(s))
}
