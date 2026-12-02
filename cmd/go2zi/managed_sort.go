package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func managedSortSymbol(pkg, symbol string) bool {
	if pkg == "sort" && symbol == "Search" {
		return true
	}
	return pkg == "slices" && (symbol == "SortFunc" || symbol == "SortStableFunc" || symbol == "Sort" || symbol == "BinarySearchFunc" || symbol == "BinarySearch")
}

// Sorting owns no Go value across callbacks. Its runtime passes element slots;
// these adapters copy the checked Go values before invoking the original GoFunc.
func (c *converter) managedSort(e *ast.CallExpr, pkg, symbol string) (string, bool) {
	if c.managed == nil || c.active.generated || !managedSortSymbol(pkg, symbol) {
		return "", false
	}
	if pkg == "sort" && symbol == "Search" {
		return c.managedSortSearch(e), true
	}
	if symbol == "BinarySearchFunc" {
		return c.managedBinarySearch(e), true
	}
	if symbol == "BinarySearch" {
		return c.managedOrderedBinarySearch(e), true
	}
	if c.managed.frame == nil {
		return c.fail(e, "Go sorting requires an owned execution context"), true
	}
	expected := 2
	if symbol == "Sort" {
		expected = 1
	}
	if len(e.Args) != expected || e.Ellipsis.IsValid() {
		return c.fail(e, "Go sorting requires checked slice and comparator arguments"), true
	}
	sliceType := c.info.TypeOf(e.Args[0])
	slice, ok := sliceType.Underlying().(*types.Slice)
	if !ok {
		return c.fail(e, "Go sorting requires a checked slice type"), true
	}
	element := slice.Elem()
	desc := c.managedType(element, e)
	if c.err != nil {
		return "", true
	}
	c.active.stdlib["go_sort"] = true
	helper := c.fresh("GoManagedSort_")
	params := []string{"execution: *GoManagedExecution", "values: " + c.typename(sliceType, e)}
	args := []string{"__go_execution", c.exprAs(e.Args[0], sliceType)}
	var body strings.Builder
	fmt.Fprintln(&body, " x: GoSlice = .{data=cast(*void)values.data,count=cast(s64)values.count,capacity=cast(s64)values.capacity}")
	runtimeName := "GoSlices" + symbol
	if symbol == "Sort" {
		fmt.Fprintf(&body, " %s(*execution.gc,x,%s)\n", runtimeName, c.managedDescriptor(desc, "execution"))
	} else {
		checked, ok := c.info.TypeOf(e.Fun).(*types.Signature)
		if !ok || checked.Params().Len() != 2 {
			return c.fail(e, "Go sorting needs a checked instantiated signature"), true
		}
		callbackType := checked.Params().At(1).Type()
		sig, ok := callbackType.Underlying().(*types.Signature)
		if !ok || sig.Variadic() || sig.Params().Len() != 2 || sig.Results().Len() != 1 || !types.Identical(sig.Params().At(0).Type(), element) || !types.Identical(sig.Params().At(1).Type(), element) || !types.Identical(sig.Results().At(0).Type(), types.Typ[types.Int]) {
			return c.fail(e, "Go sorting comparator requires checked func(E,E) int"), true
		}
		invokeType := c.managedFunctionType(sig, e)
		params = append(params, "compare: GoFunc(GoSortCompare)")
		create := c.managedSortCompare(sig, invokeType, e)
		slot := c.managedSlot()
		args = append(args, fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", create, slot, c.exprAs(e.Args[1], callbackType)))
		fmt.Fprintf(&body, " %s(*execution.gc,x,%s,compare)\n", runtimeName, c.managedDescriptor(desc, "execution"))
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+") {\n"+body.String()+"}\n")
	return helper + "(" + strings.Join(args, ",") + ")", true
}

func (c *converter) managedSortCompare(sig *types.Signature, invokeType string, node ast.Node) string {
	thunk, create := c.fresh("GoManagedSortCompare_"), c.fresh("GoManagedSortCompareValue_")
	elementType := c.typename(sig.Params().At(0).Type(), node)
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (gc: *GoContext,environment: *void,leftSlot: *void,rightSlot: *void) -> s64 {\n execution:=cast(*GoManagedExecution)gc\n compare: %s\n GoManagedCopy(cast(*void)*compare,environment,cast(s64)size_of(%s))\n GoFuncCheck(gc,compare)\n left: %s\n right: %s\n GoManagedCopy(cast(*void)*left,leftSlot,cast(s64)size_of(%s))\n GoManagedCopy(cast(*void)*right,rightSlot,cast(s64)size_of(%s))\n return cast(s64)compare.code(execution,compare.env,left,right)\n}\n", thunk, invokeType, invokeType, elementType, elementType, elementType, elementType)
	// The adapter's environment is another GoFunc record; GoLayoutFunc traces its
	// env word while keeping typed code pointers out of the collector roots.
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution,frame: s64,slot: s64,compare: %s) -> GoFunc(GoSortCompare) {\n environment:=GoNew(*execution.gc,GoLayoutFunc(*execution.gc))\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),environment)\n GoManagedCopy(environment,cast(*void)*compare,cast(s64)size_of(%s))\n result: GoFunc(GoSortCompare) = .{code=%s,env=environment}\n return result\n}\n", create, invokeType, invokeType, thunk)
	c.active.externs = append(c.active.externs, body.String())
	return create
}
