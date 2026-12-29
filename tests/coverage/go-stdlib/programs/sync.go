package main

import (
	"fmt"
	"sync"
)

func wake(c *sync.Cond) { c.L.Lock(); c.Signal(); c.L.Unlock() }
func main() {
	n := 0
	f := sync.OnceFunc(func() { n++ })
	f()
	f()
	g := sync.OnceValue(func() int { n++; return n * 5 })
	fmt.Println(g(), g(), n)
	h := sync.OnceValues(func() (int, string) { n++; return n, "cached" })
	a, b := h()
	c, d := h()
	fmt.Println(a, b, c, d, n)
	var mu sync.Mutex
	cond := sync.NewCond(&mu)
	mu.Lock()
	go wake(cond)
	cond.Wait()
	fmt.Println(mu.TryLock())
	mu.Unlock()
	fmt.Println(mu.TryLock())
	mu.Unlock()
}
