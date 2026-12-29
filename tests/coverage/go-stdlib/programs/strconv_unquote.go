package main

import (
	"fmt"
	"strconv"
)

func main() {
	s, e := strconv.Unquote(`"\x41\u03bb\101"`)
	fmt.Println(s, e == nil)
	p, f := strconv.QuotedPrefix(`"hi\"!"tail`)
	fmt.Println(p, f == nil)
	c, m, t, g := strconv.UnquoteChar(`\u03bbrest`, '"')
	fmt.Println(c, m, t, g == nil)
	v, h := strconv.Unquote(`'ab'`)
	fmt.Println(v, h.Error())
}
