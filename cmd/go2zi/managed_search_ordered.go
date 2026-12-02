package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

// Ordered search uses the runtime's Go ordering (including NaNs and signed
// zero). Keep both evaluated arguments rooted while descriptors are resolved.
func (c *converter) managedOrderedBinarySearch(e *ast.CallExpr) string {
	if c.managed.frame == nil {
		return c.fail(e, "Go binary search requires an owned execution context")
	}
	checked, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || checked.Params().Len() != 2 || len(e.Args) != 2 || e.Ellipsis.IsValid() {
		return c.fail(e, "ordered Go binary search requires checked slice and target arguments")
	}
	sliceType, target := checked.Params().At(0).Type(), checked.Params().At(1).Type()
	slice, ok := sliceType.Underlying().(*types.Slice)
	if !ok || !types.Identical(slice.Elem(), target) {
		return c.fail(e, "ordered Go binary search requires matching checked element and target types")
	}
	basic, ok := target.Underlying().(*types.Basic)
	if !ok || basic.Info()&(types.IsInteger|types.IsFloat|types.IsString) == 0 {
		return c.fail(e, "ordered Go binary search requires a checked ordered element type")
	}
	tuple, ok := c.info.TypeOf(e).(*types.Tuple)
	if !ok || tuple.Len() != 2 || !types.Identical(tuple.At(0).Type(), types.Typ[types.Int]) || !types.Identical(tuple.At(1).Type(), types.Typ[types.Bool]) {
		return c.fail(e, "Go binary search requires checked (int,bool) results")
	}
	desc := c.managedType(target, e)
	resultType := c.typename(tuple, e)
	sliceName, targetName := c.typename(sliceType, e), c.typename(target, e)
	if c.err != nil {
		return ""
	}
	targetWords := c.managedRootWords(target)
	c.active.stdlib["go_sort"] = true
	helper, layoutField := c.fresh("GoManagedOrderedSearch_"), c.fresh("ordered_search_roots_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution,values: %s,target: %s) -> %s {\n", helper, sliceName, targetName, resultType)
	fmt.Fprintf(&body, " if execution.%s < 0 {\n layout:=GoLayoutBegin(*execution.gc.registry,%d*cast(s64)size_of(usize),cast(s64)size_of(usize))\n", layoutField, targetWords+1)
	fmt.Fprintf(&body, " for slot: cast(s64)0..%d {GoLayoutPointer(*execution.gc.registry,layout,slot*cast(s64)size_of(usize))}\n", targetWords)
	fmt.Fprintf(&body, " if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort(\"Go collector: invalid ordered search roots\")}\n execution.%s=layout\n }\n frame:=GoFrameOpen(*execution.gc,execution.%s)\n defer GoFrameClose(*execution.gc,frame)\n", layoutField, layoutField)
	c.managedRootFields(&body, sliceType, "values", "0", "execution", "frame")
	c.managedRootFields(&body, target, "target", "1", "execution", "frame")
	body.WriteString(" x: GoSlice = .{data=cast(*void)values.data,count=cast(s64)values.count,capacity=cast(s64)values.capacity}\n")
	fmt.Fprintf(&body, " index,found:=GoSlicesBinarySearch(*execution.gc,x,%s,cast(*void)*target)\n result: %s\n result.value_0=cast(isize)index\n result.value_1=found\n return result\n}\n", c.managedDescriptor(desc, "execution"), resultType)
	c.active.externs = append(c.active.externs, body.String())
	return helper + "(__go_execution," + c.exprAs(e.Args[0], sliceType) + "," + c.exprAs(e.Args[1], target) + ")"
}
