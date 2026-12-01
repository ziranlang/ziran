package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

// Search receives a Go int predicate; the portable runtime uses s64 indexes.
// Since the runtime only passes indexes in [0,n), narrowing is safe even on
// 32-bit targets. Delay the nil-function check until a predicate is invoked.
func (c *converter) managedSortSearch(call *ast.CallExpr) string {
	if c.managed.frame == nil {
		return c.fail(call, "Go sort.Search requires an owned execution context")
	}
	checked, ok := c.info.TypeOf(call.Fun).(*types.Signature)
	if !ok || checked.Params().Len() != 2 || checked.Results().Len() != 1 || len(call.Args) != 2 || call.Ellipsis.IsValid() || !types.Identical(checked.Params().At(0).Type(), types.Typ[types.Int]) || !types.Identical(checked.Results().At(0).Type(), types.Typ[types.Int]) {
		return c.fail(call, "Go sort.Search requires checked (int,func(int)bool) int")
	}
	predicateType := checked.Params().At(1).Type()
	sig, ok := predicateType.Underlying().(*types.Signature)
	if !ok || sig.Variadic() || sig.Params().Len() != 1 || sig.Results().Len() != 1 || !types.Identical(sig.Params().At(0).Type(), types.Typ[types.Int]) || !types.Identical(sig.Results().At(0).Type(), types.Typ[types.Bool]) {
		return c.fail(call, "Go sort.Search predicate requires checked func(int) bool")
	}
	invokeType := c.managedFunctionType(sig, call)
	if c.err != nil {
		return ""
	}
	c.active.stdlib["go_sort"] = true
	helper, thunk := c.fresh("GoManagedSortSearch_"), c.fresh("GoManagedSearchPredicate_")
	layoutField := c.fresh("sort_search_roots_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var b strings.Builder
	fmt.Fprintf(&b, `%s :: (gc: *GoContext,environment: *void,index: s64) -> bool {
 execution:=cast(*GoManagedExecution)gc
 predicate: %s
 GoManagedCopy(cast(*void)*predicate,environment,cast(s64)size_of(%s))
 GoFuncCheck(gc,predicate)
 return predicate.code(execution,predicate.env,cast(isize)index)
}
`, thunk, invokeType, invokeType)
	fmt.Fprintf(&b, `%s :: (execution: *GoManagedExecution,n: isize,predicate: %s) -> isize {
 if execution.%s < 0 {
 layout:=GoLayoutBegin(*execution.gc.registry,2*cast(s64)size_of(usize),cast(s64)size_of(usize))
 GoLayoutPointer(*execution.gc.registry,layout,0)
 GoLayoutPointer(*execution.gc.registry,layout,cast(s64)size_of(usize))
 if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort("Go collector: invalid sort.Search roots")}
 execution.%s=layout
 }
 frame:=GoFrameOpen(*execution.gc,execution.%s)
 defer GoFrameClose(*execution.gc,frame)
`, helper, invokeType, layoutField, layoutField, layoutField)
	c.managedRootFields(&b, predicateType, "predicate", "0", "execution", "frame")
	fmt.Fprintf(&b, ` environment:=GoNew(*execution.gc,GoLayoutFunc(*execution.gc))
 GoFrameSet(*execution.gc,frame,cast(s64)size_of(usize),environment)
 GoManagedCopy(environment,cast(*void)*predicate,cast(s64)size_of(%s))
 callback: GoFunc(GoSortPredicate) = .{code=%s,env=environment}
 return cast(isize)GoSortSearch(*execution.gc,cast(s64)n,callback)
}
`, invokeType, thunk)
	c.active.externs = append(c.active.externs, b.String())
	return helper + "(__go_execution," + c.exprAs(call.Args[0], types.Typ[types.Int]) + "," + c.exprAs(call.Args[1], predicateType) + ")"
}
