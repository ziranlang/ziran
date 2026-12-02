package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func (c *converter) managedBinarySearch(e *ast.CallExpr) string {
	if c.managed.frame == nil {
		return c.fail(e, "Go binary search requires an owned execution context")
	}
	checked, ok := c.info.TypeOf(e.Fun).(*types.Signature)
	if !ok || checked.Params().Len() != 3 || len(e.Args) != 3 || e.Ellipsis.IsValid() {
		return c.fail(e, "Go binary search needs checked slice, target and comparator arguments")
	}
	sliceType := checked.Params().At(0).Type()
	slice, ok := sliceType.Underlying().(*types.Slice)
	if !ok {
		return c.fail(e, "Go binary search requires a checked slice type")
	}
	element, target := slice.Elem(), checked.Params().At(1).Type()
	compareType := checked.Params().At(2).Type()
	sig, ok := compareType.Underlying().(*types.Signature)
	if !ok || sig.Variadic() || sig.Params().Len() != 2 || sig.Results().Len() != 1 || !types.Identical(sig.Params().At(0).Type(), element) || !types.Identical(sig.Params().At(1).Type(), target) || !types.Identical(sig.Results().At(0).Type(), types.Typ[types.Int]) {
		return c.fail(e, "Go binary search comparator requires checked func(E,T) int")
	}
	tuple, ok := c.info.TypeOf(e).(*types.Tuple)
	if !ok || tuple.Len() != 2 || !types.Identical(tuple.At(0).Type(), types.Typ[types.Int]) || !types.Identical(tuple.At(1).Type(), types.Typ[types.Bool]) {
		return c.fail(e, "Go binary search requires checked (int,bool) results")
	}
	desc := c.managedType(element, e)
	invokeType := c.managedFunctionType(sig, e)
	resultType := c.typename(tuple, e)
	if c.err != nil {
		return ""
	}
	targetWords := c.managedRootWords(target)
	if targetWords > int(^uint(0)>>1)/8-3 {
		return c.fail(e, "Go binary search target roots exceed representable size")
	}
	c.active.stdlib["go_sort"] = true
	create := c.managedSearchCompare(sig, invokeType, e)
	helper := c.fresh("GoManagedBinarySearch_")
	layoutField := c.fresh("search_roots_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution, values: %s, target: %s, compare: %s) -> %s {\n", helper, c.typename(sliceType, e), c.typename(target, e), invokeType, resultType)
	fmt.Fprintf(&body, " if execution.%s < 0 {\n layout:=GoLayoutBegin(*execution.gc.registry,%d*cast(s64)size_of(usize),cast(s64)size_of(usize))\n", layoutField, targetWords+3)
	fmt.Fprintf(&body, " for slot: cast(s64)0..%d { GoLayoutPointer(*execution.gc.registry,layout,slot*cast(s64)size_of(usize)) }\n", targetWords+2)
	fmt.Fprintf(&body, " if !GoLayoutEnd(*execution.gc.registry,layout) {GoFatalAbort(\"Go collector: invalid binary search roots\")}\n execution.%s=layout\n }\n frame:=GoFrameOpen(*execution.gc,execution.%s)\n defer GoFrameClose(*execution.gc,frame)\n", layoutField, layoutField)
	c.managedRootFields(&body, sliceType, "values", "0", "execution", "frame")
	c.managedRootFields(&body, target, "target", "1", "execution", "frame")
	c.managedRootFields(&body, compareType, "compare", fmt.Sprint(targetWords+1), "execution", "frame")
	fmt.Fprintf(&body, " comparator: GoFunc(GoSortTarget) = %s(execution,frame,%d,compare)\n", create, targetWords+2)
	body.WriteString(" x: GoSlice = .{data=cast(*void)values.data,count=cast(s64)values.count,capacity=cast(s64)values.capacity}\n")
	fmt.Fprintf(&body, " index, found := GoSlicesBinarySearchFunc(*execution.gc,x,%s,cast(*void)*target,comparator)\n result: %s\n result.value_0=cast(isize)index\n result.value_1=found\n return result\n}\n", c.managedDescriptor(desc, "execution"), resultType)
	c.active.externs = append(c.active.externs, body.String())
	args := []string{"__go_execution", c.exprAs(e.Args[0], sliceType), c.exprAs(e.Args[1], target), c.exprAs(e.Args[2], compareType)}
	return helper + "(" + strings.Join(args, ",") + ")"
}

// The runtime accepts erased element/target slots. Snapshot both checked Go
// values before invocation. The enclosing search roots the slice, target and
// original comparator; the wrapper's traced environment keeps its GoFunc alive.
func (c *converter) managedSearchCompare(sig *types.Signature, invokeType string, node ast.Node) string {
	thunk, create := c.fresh("GoManagedSearchCompare_"), c.fresh("GoManagedSearchCompareValue_")
	elementType := c.typename(sig.Params().At(0).Type(), node)
	targetType := c.typename(sig.Params().At(1).Type(), node)
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (gc: *GoContext,environment: *void,elementSlot: *void,targetSlot: *void) -> s64 {\n execution:=cast(*GoManagedExecution)gc\n compare: %s\n GoManagedCopy(cast(*void)*compare,environment,cast(s64)size_of(%s))\n GoFuncCheck(gc,compare)\n element: %s\n target: %s\n GoManagedCopy(cast(*void)*element,elementSlot,cast(s64)size_of(%s))\n GoManagedCopy(cast(*void)*target,targetSlot,cast(s64)size_of(%s))\n return cast(s64)compare.code(execution,compare.env,element,target)\n}\n", thunk, invokeType, invokeType, elementType, targetType, elementType, targetType)
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution,frame: s64,slot: s64,compare: %s) -> GoFunc(GoSortTarget) {\n environment:=GoNew(*execution.gc,GoLayoutFunc(*execution.gc))\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),environment)\n GoManagedCopy(environment,cast(*void)*compare,cast(s64)size_of(%s))\n result: GoFunc(GoSortTarget) = .{code=%s,env=environment}\n return result\n}\n", create, invokeType, invokeType, thunk)
	c.active.externs = append(c.active.externs, body.String())
	return create
}
