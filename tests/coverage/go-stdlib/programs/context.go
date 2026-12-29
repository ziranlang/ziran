package main

import (
	"context"
	"errors"
	"fmt"
)

func main() {
	root := context.Background()
	fmt.Println(root.Done() == nil, context.TODO().Err() == nil)
	p, cancel := context.WithCancelCause(root)
	v := context.WithValue(p, "profile", "local")
	child, stop := context.WithCancel(v)
	defer stop()
	isolated := context.WithoutCancel(child)
	fmt.Println(isolated.Value("profile").(string), isolated.Done() == nil)
	done := make(chan int, 1)
	off := context.AfterFunc(child, func() { done <- 42 })
	reason := errors.New("expired")
	cancel(reason)
	fmt.Println(<-done, off(), child.Err() == context.Canceled, context.Cause(child) == reason, isolated.Err() == nil)
	stop()
	fmt.Println(context.Cause(child).Error())
}
