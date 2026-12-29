package main

import (
	"fmt"
	"strings"
)

type state struct{ W int }

func (s state) Write(p []byte) (int, error) { return len(p), nil }
func (s state) Flag(c int) bool             { return c == '+' || c == '0' }
func (s state) Width() (int, bool)          { return s.W, true }
func (s state) Precision() (int, bool)      { return 3, true }
func main() {
	var i int
	var t string
	var b bool
	n, e := fmt.Sscan("-7 hi true", &i, &t, &b)
	fmt.Println(n, e == nil, i, t, b)
	a, f := fmt.Sscanf("id=2a/ok", "id=%x/%s", &i, &t)
	fmt.Println(a, f == nil, i, t)
	c, g := fmt.Sscanln("5 extra", &i)
	fmt.Println(c, g != nil, i)
	r := strings.NewReader("12 hello\n7f\n88 end\n")
	m, h := fmt.Fscan(r, &i, &t)
	fmt.Println(m, h == nil, i, t)
	j, k := fmt.Fscanf(r, "%x", &i)
	fmt.Println(j, k == nil, i)
	q, l := fmt.Fscanln(r, &i, &t)
	fmt.Println(q, l == nil, i, t)
	u, v := fmt.Fscanf(r, "%d %s", &i, &t)
	fmt.Println(u, v == nil, i, t)
	fmt.Println(fmt.FormatString(state{W: 8}, 'f'))
}
