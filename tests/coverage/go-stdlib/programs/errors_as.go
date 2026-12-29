package main

import (
	"errors"
	"fmt"
)

type failure struct{ Code int }

func (f failure) Error() string { return "bad" }
func main() {
	x := failure{Code: 42}
	e := fmt.Errorf("wrapped: %w", x)
	var target failure
	ok := errors.As(e, &target)
	v, found := errors.AsType[failure](e)
	_, absent := errors.AsType[failure](errors.New("other"))
	fmt.Println(ok, target.Code, found, v.Code, absent)
}
