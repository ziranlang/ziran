package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

func managedBuilderType(t types.Type) bool {
	if t == nil {
		return false
	}
	named, ok := types.Unalias(t).(*types.Named)
	return ok && named.Obj().Pkg() != nil && named.Obj().Pkg().Path() == "strings" && named.Obj().Name() == "Builder"
}

func managedBuilderMethod(name string) bool {
	switch name {
	case "Grow", "WriteString", "WriteByte", "WriteRune", "Write", "String", "Len", "Cap", "Reset":
		return true
	}
	return false
}

func (c *converter) managedBuilderSelection(call *ast.CallExpr) (*ast.SelectorExpr, *types.Selection) {
	selector, ok := ast.Unparen(call.Fun).(*ast.SelectorExpr)
	if !ok {
		return nil, nil
	}
	selection := c.info.Selections[selector]
	if selection == nil || !managedBuilderMethod(selection.Obj().Name()) {
		return nil, nil
	}
	fn, ok := selection.Obj().(*types.Func)
	if !ok {
		return nil, nil
	}
	sig := fn.Type().(*types.Signature)
	if sig.Recv() == nil {
		return nil, nil
	}
	pointer, ok := sig.Recv().Type().(*types.Pointer)
	if !ok || !managedBuilderType(pointer.Elem()) {
		return nil, nil
	}
	return selector, selection
}

func (c *converter) managedBuilderCall(call *ast.CallExpr) (string, bool) {
	if c.managed == nil || c.active.generated {
		return "", false
	}
	selector, selection := c.managedBuilderSelection(call)
	if selection == nil {
		return "", false
	}
	method := selection.Obj().Name()
	if c.managed.frame == nil || len(selection.Index()) != 1 {
		return c.fail(call, "Go Builder.%s requires an owned execution context and direct checked receiver", method), true
	}
	sig, ok := c.info.TypeOf(call.Fun).(*types.Signature)
	if !ok || sig.Variadic() || call.Ellipsis.IsValid() || sig.TypeParams().Len() != 0 {
		return c.fail(call, "Go Builder.%s requires a checked nonvariadic signature", method), true
	}
	methodSig := selection.Obj().Type().(*types.Signature)
	receiverType := methodSig.Recv().Type()
	var params, results []types.Type
	errType := types.Universe.Lookup("error").Type()
	switch method {
	case "Grow":
		params = []types.Type{types.Typ[types.Int]}
	case "WriteString":
		params = []types.Type{types.Typ[types.String]}
		results = []types.Type{types.Typ[types.Int], errType}
	case "WriteByte":
		params = []types.Type{types.Typ[types.Uint8]}
		results = []types.Type{errType}
	case "WriteRune":
		params = []types.Type{types.Typ[types.Int32]}
		results = []types.Type{types.Typ[types.Int], errType}
	case "Write":
		params = []types.Type{types.NewSlice(types.Typ[types.Uint8])}
		results = []types.Type{types.Typ[types.Int], errType}
	case "String":
		results = []types.Type{types.Typ[types.String]}
	case "Len", "Cap":
		results = []types.Type{types.Typ[types.Int]}
	}
	if methodSig.Params().Len() != len(params) || sig.Results().Len() != len(results) {
		return c.fail(call, "Go Builder.%s requires checked argument and result arity", method), true
	}
	for i, t := range params {
		if !types.Identical(methodSig.Params().At(i).Type(), t) {
			return c.fail(call, "Go Builder.%s requires checked argument types", method), true
		}
	}
	for i, t := range results {
		if !types.Identical(sig.Results().At(i).Type(), t) {
			return c.fail(call, "Go Builder.%s requires checked result types", method), true
		}
	}

	args := []string{"__go_execution"}
	first := 0
	switch selection.Kind() {
	case types.MethodVal:
		// selectedReceiver performs Go's implicit address-taking; managedRoot
		// keeps that stable cell alive before the argument is evaluated.
		args = append(args, c.managedRoot(c.selectedReceiver(c.expr(selector.X), selection, call), receiverType))
	case types.MethodExpr:
		if len(call.Args) == 0 || sig.Params().Len() == 0 || !types.Identical(sig.Params().At(0).Type(), receiverType) {
			return c.fail(call, "Go Builder.%s method expression requires a checked receiver", method), true
		}
		args = append(args, c.exprAs(call.Args[0], receiverType))
		first = 1
	default:
		return c.fail(call, "Go Builder.%s requires a checked direct call", method), true
	}
	if len(call.Args) != len(params)+first || sig.Params().Len() != len(params)+first {
		return c.fail(call, "Go Builder.%s requires checked call arity", method), true
	}
	decls := []string{"execution: *GoManagedExecution", "builder: *GoBuilder"}
	for i, t := range params {
		if !types.Identical(sig.Params().At(i+first).Type(), t) {
			return c.fail(call, "Go Builder.%s requires checked call argument types", method), true
		}
		decls = append(decls, "value: "+c.typename(t, call))
		args = append(args, c.exprAs(call.Args[i+first], t))
	}
	c.active.stdlib["go_strings"] = true
	helper := c.fresh("GoManagedBuilder" + method + "_")
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (%s)", helper, strings.Join(decls, ","))
	resultType := ""
	if len(results) == 1 {
		resultType = c.typename(results[0], call)
	} else if len(results) > 1 {
		resultType = c.typename(sig.Results(), call)
	}
	if resultType != "" {
		fmt.Fprintf(&body, " -> %s", resultType)
	}
	body.WriteString(" {\n if builder == null {GoPanicNil(*execution.gc)}\n")
	// The existing runtime owns copy checks and growth. Read-only methods and
	// Reset deliberately do not copy-check, matching the Go Builder contract.
	switch method {
	case "Grow":
		body.WriteString(" GoBuilderGrow(*execution.gc,builder,cast(s64)value)\n")
	case "Reset":
		body.WriteString(" GoBuilderReset(builder)\n")
	case "String":
		body.WriteString(" return GoBuilderString(builder)\n")
	case "Len", "Cap":
		fmt.Fprintf(&body, " return cast(isize)GoBuilder%s(builder)\n", method)
	case "WriteByte":
		fmt.Fprintf(&body, " GoBuilderWriteByte(*execution.gc,builder,value)\n result: %s\n return result\n", resultType)
	case "WriteString", "WriteRune", "Write":
		argument := "value"
		if method == "Write" {
			// Write consumes only the checked byte view, never its capacity.
			body.WriteString(" bytes: GoSlice = .{data=cast(*void)value.data,count=cast(s64)value.count,capacity=cast(s64)value.capacity}\n")
			argument = "bytes"
		}
		fmt.Fprintf(&body, " count:=GoBuilder%s(*execution.gc,builder,%s)\n result: %s\n result.value_0=cast(isize)count\n return result\n", method, argument, resultType)
	}
	body.WriteString("}\n")
	if c.err != nil {
		return "", true
	}
	c.active.externs = append(c.active.externs, body.String())
	return helper + "(" + strings.Join(args, ",") + ")", true
}
