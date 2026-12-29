package main

import (
	"bytes"
	"fmt"
)

func main() {
	a := []byte("banana")
	b := []byte("na")
	c := bytes.Clone(a)
	c[0] = 'B'
	fmt.Println(bytes.Equal(a, c), bytes.Compare(a, c), bytes.Index(a, b), bytes.LastIndex(a, b), bytes.IndexByte(a, 'a'), bytes.LastIndexByte(a, 'a'), bytes.Count(a, b))
	fmt.Println(bytes.Contains(a, b), bytes.HasPrefix(a, b), bytes.HasSuffix(a, b), string(c), string(bytes.Repeat(b, 2)), string(bytes.TrimPrefix(a, []byte("ban"))), string(bytes.TrimSuffix(a, b)))
	fmt.Println(string(bytes.ReplaceAll(a, b, []byte("!"))), string(bytes.ToUpper(a)), string(bytes.ToLower(c)), string(bytes.TrimSpace([]byte(" x\t"))))
}
