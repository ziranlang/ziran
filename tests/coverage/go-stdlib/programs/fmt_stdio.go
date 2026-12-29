package main

import "fmt"

func main() {
	var n int
	var s string
	a, e := fmt.Scan(&n, &s)
	fmt.Println(a, e == nil, n, s)
	b, f := fmt.Scanf("%x", &n)
	fmt.Println(b, f == nil, n)
	c, g := fmt.Scanln(&n, &s)
	fmt.Println(c, g == nil, n, s)
	x, h := fmt.Print("λ", 42)
	y, j := fmt.Printf(" / %s=%d\n", s, n)
	fmt.Println(x, h == nil, y, j == nil)
}
