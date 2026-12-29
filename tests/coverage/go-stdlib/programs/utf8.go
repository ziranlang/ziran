package main

import (
	"fmt"
	"unicode/utf8"
)

func main() {
	s := "é海🍋"
	fmt.Println(len(s), utf8.RuneCountInString(s), utf8.ValidString(s), utf8.FullRuneInString(s), utf8.FullRuneInString(""), utf8.ValidRune(0xd800), utf8.RuneLen('海'), utf8.RuneStart(128))
	a, n := utf8.DecodeRuneInString(s)
	b, m := utf8.DecodeLastRuneInString(s)
	fmt.Println(a, n, b, m)
}
