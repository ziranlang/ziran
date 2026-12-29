package main

import (
	"errors"
	"fmt"
)

func main() {
	e := errors.New("missing")
	f := errors.New("missing")
	fmt.Println(e.Error(), errors.Is(e, e), errors.Is(e, f), errors.Unwrap(e) == nil)
	both := errors.Join(e, f)
	fmt.Println(both.Error(), errors.Is(both, f))
	wrapped := fmt.Errorf("lookup: %w", e)
	fmt.Println(wrapped.Error(), errors.Is(wrapped, e), errors.Unwrap(wrapped) == e)
}
