package main

import (
	"fmt"
	"unicode/utf8"
)

func main() {
	s := make([]byte, 4)
	n := utf8.EncodeRune(s, '🍋')
	fmt.Println(n, s[0], s[3], utf8.Valid(s), utf8.FullRune(s[:3]), utf8.FullRune(s))
	s = utf8.AppendRune(s, 'ñ')
	r, width := utf8.DecodeLastRune(s)
	fmt.Println(r, width, utf8.RuneCount(s), string(s))
	bad := []byte{0xe0, 0x80, 0x80, 0xc2}
	x, k := utf8.DecodeRune(bad)
	y, m := utf8.DecodeLastRune(bad)
	fmt.Println(utf8.Valid(bad), utf8.FullRune(bad[:2]), utf8.RuneCount(bad), x, k, y, m)
	empty := []byte{}
	z, w := utf8.DecodeRune(empty)
	fmt.Println(z, w, utf8.FullRune(empty), utf8.Valid(empty))
}
