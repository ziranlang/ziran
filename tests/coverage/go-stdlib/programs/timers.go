package main

import (
	"fmt"
	"time"
)

func main() {
	start := time.Now()
	time.Sleep(time.Millisecond)
	fmt.Println(time.Since(start) >= 0, time.Until(start) <= 0)
	t := time.NewTimer(time.Millisecond)
	first := <-t.C
	fmt.Println(first.Before(start), t.Stop())
	ticker := time.NewTicker(time.Millisecond)
	second := <-ticker.C
	ticker.Stop()
	fmt.Println(second.Before(first))
	ch := make(chan int, 1)
	a := time.AfterFunc(time.Millisecond, func() { ch <- 7 })
	fmt.Println(<-ch, a.Stop())
	b := <-time.After(time.Millisecond)
	c := <-time.Tick(time.Millisecond)
	fmt.Println(c.Before(b))
}
