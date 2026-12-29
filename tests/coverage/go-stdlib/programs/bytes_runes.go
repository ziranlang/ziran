package main

import (
	"bytes"
	"fmt"
	"unicode"
)

func dash(r rune) bool { return r == '-' }
func change(r rune) rune {
	if r == '-' {
		return -1
	}
	return r + 1
}
func main() {
	s := []byte("-ab-é--")
	fmt.Println(bytes.IndexFunc(s, dash), bytes.LastIndexFunc(s, dash), bytes.ContainsFunc(s, dash), string(bytes.Map(change, s)))
	fmt.Println(string(bytes.TrimFunc(s, dash)), string(bytes.TrimLeftFunc(s, dash)), string(bytes.TrimRightFunc(s, dash)))
	parts := bytes.FieldsFunc(s, dash)
	fmt.Println(len(parts), string(parts[1]))
	fmt.Println(string(bytes.ToValidUTF8([]byte{65, 255, 254, 66}, []byte("?"))), string(bytes.Title([]byte("go abc-def"))))
	fmt.Println(string(bytes.ToLowerSpecial(unicode.TurkishCase, []byte("I"))), string(bytes.ToTitleSpecial(unicode.AzeriCase, []byte("i"))), string(bytes.ToUpperSpecial(unicode.TurkishCase, []byte("i"))))
	for p := range bytes.FieldsSeq([]byte("one  two")) {
		fmt.Println(string(p))
	}
	for p := range bytes.FieldsFuncSeq(s, dash) {
		fmt.Println(string(p))
	}
	for p := range bytes.Lines([]byte("a\nb\nc")) {
		fmt.Println(string(p))
	}
	for p := range bytes.SplitSeq([]byte("a,b,"), []byte(",")) {
		fmt.Println(string(p))
	}
	for p := range bytes.SplitAfterSeq([]byte("a,b,"), []byte(",")) {
		fmt.Println(string(p))
	}
}
