package main

import (
	"bytes"
	"fmt"
)

func main() {
	a := fmt.Append([]byte("Go"), 1, 2)
	b := fmt.Appendf(a, "-%s-%d", "ok", 7)
	c := fmt.Appendln(b, "X", true)
	fmt.Println(string(c))
	w := bytes.NewBufferString("log:")
	n, err := fmt.Fprint(w, "n=", 1, 2)
	fmt.Fprintf(w, "/%x/", 255)
	fmt.Fprintln(w, "end", true)
	fmt.Println(n, err == nil, w.String())
}
