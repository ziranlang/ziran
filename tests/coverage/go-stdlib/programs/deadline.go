package main

import (
	"context"
	"errors"
	"fmt"
	"time"
)

func main() {
	p := context.Background()
	past := time.Unix(1, 0)
	a, stop := context.WithDeadline(p, past)
	defer stop()
	fmt.Println(a.Err() == context.DeadlineExceeded)
	cause := errors.New("limit")
	b, stopB := context.WithDeadlineCause(p, past, cause)
	defer stopB()
	fmt.Println(context.Cause(b) == cause)
	c, cancel := context.WithTimeout(p, time.Hour)
	_, ok := c.Deadline()
	cancel()
	fmt.Println(ok, c.Err() == context.Canceled)
	d, stopD := context.WithTimeoutCause(p, time.Millisecond, cause)
	defer stopD()
	<-d.Done()
	fmt.Println(context.Cause(d) == cause, d.Err() == context.DeadlineExceeded)
}
