package main

import (
	"fmt"
	"strings"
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
	s := "-ab-é--"
	fmt.Println(strings.IndexFunc(s, dash), strings.LastIndexFunc(s, dash), strings.ContainsFunc(s, dash), strings.Map(change, s))
	fmt.Println(strings.TrimFunc(s, dash), strings.TrimLeftFunc(s, dash), strings.TrimRightFunc(s, dash))
	parts := strings.FieldsFunc(s, dash)
	fmt.Println(len(parts), parts[1])
	fmt.Println(strings.ToValidUTF8(s, "?"), strings.Title("go abc-def"))
	fmt.Println(strings.ToLowerSpecial(unicode.TurkishCase, "I"), strings.ToTitleSpecial(unicode.AzeriCase, "i"), strings.ToUpperSpecial(unicode.TurkishCase, "i"))
	r := strings.NewReplacer("aa", "X", "a", "Y")
	fmt.Println(r.Replace("aaa"))
	for p := range strings.FieldsSeq("one  two") {
		fmt.Println(p)
	}
	for p := range strings.FieldsFuncSeq(s, dash) {
		fmt.Println(p)
	}
	for p := range strings.Lines("a\nb\nc") {
		fmt.Println(p)
	}
	for p := range strings.SplitSeq("a,b,", ",") {
		fmt.Println(p)
	}
	for p := range strings.SplitAfterSeq("a,b,", ",") {
		fmt.Println(p)
	}
}
