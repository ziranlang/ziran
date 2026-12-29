package main

import (
	"fmt"
	"strconv"
)

func main() {
	a, err := strconv.Atoi("-345")
	fmt.Println(a, err == nil)
	b, e := strconv.ParseInt("-0x_7f", 0, 8)
	fmt.Println(b, e == nil, strconv.FormatInt(b, 16))
	c, f := strconv.ParseUint("101101", 2, 8)
	fmt.Println(c, f == nil, strconv.FormatUint(c, 36))
	d, g := strconv.ParseUint("256", 10, 8)
	fmt.Println(d, g.Error())
	h, j := strconv.ParseBool("True")
	fmt.Println(h, j == nil)
	k, l := strconv.ParseBool("yes")
	fmt.Println(k, l.Error())
	s := strconv.AppendBool([]byte("="), false)
	s = strconv.AppendInt(s, -12, 2)
	s = strconv.AppendUint(s, 255, 16)
	fmt.Println(string(s))
}
