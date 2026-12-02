package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"io"
	"strings"
)

type managedResultType struct {
	typ   *types.Tuple
	owner *module
	name  string
}

func (c *converter) managedResultType(t *types.Tuple, node ast.Node) string {
	for _, result := range c.managed.results {
		if types.Identical(result.typ, t) {
			if result.owner != c.active {
				if alias := c.importAlias(result.owner); alias != "" {
					return alias + "." + result.name
				}
			}
			return result.name
		}
	}
	// Put the ABI in a declaration module, rather than whichever caller is
	// translated first. Aggregate payloads use traced storage so result fields
	// never introduce by-value C header cycles between source modules.
	owner := c.active
search:
	for _, file := range c.files {
		if c.modules[file] == nil || c.modules[file].generated {
			continue
		}
		for _, decl := range file.Decls {
			if fn, ok := decl.(*ast.FuncDecl); ok {
				if obj, ok := c.object(fn.Name).(*types.Func); ok && types.Identical(obj.Type().(*types.Signature).Results(), t) {
					owner = c.modules[file]
					break search
				}
			}
		}
	}
	previous := c.active
	c.active = owner
	name := c.fresh("GoManagedResults_")
	c.managed.results = append(c.managed.results, managedResultType{t, owner, name})
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: struct {\n", name)
	for i := 0; i < t.Len(); i++ {
		field := "*void"
		if !managedResultIndirect(t.At(i).Type()) {
			field = c.typename(t.At(i).Type(), node)
		}
		fmt.Fprintf(&b, " value_%d: %s\n", i, field)
	}
	b.WriteString("}\n")
	owner.externs = append(owner.externs, b.String())
	c.active = previous
	if owner != c.active {
		if alias := c.importAlias(owner); alias != "" {
			return alias + "." + name
		}
	}
	return name
}

// Aggregate packet fields own private value copies, not references to the
// author's source variables. Logical result identity remains its checked type.
func managedResultIndirect(t types.Type) bool {
	switch t.Underlying().(type) {
	case *types.Struct, *types.Array:
		return true
	}
	return false
}

func (c *converter) managedResultProjection(tuple *types.Tuple, packet string, index int, node ast.Node) string {
	value := fmt.Sprintf("(%s).value_%d", packet, index)
	if managedResultIndirect(tuple.At(index).Type()) {
		return "(cast(*" + c.typename(tuple.At(index).Type(), node) + ")" + value + ").*"
	}
	return value
}

func (c *converter) managedResultStoredValue(t types.Type, value string, node ast.Node) string {
	if !managedResultIndirect(t) {
		return value
	}
	typ := c.typename(t, node)
	helper := c.fresh("GoManagedResultStore_")
	layoutField := c.fresh("result_layout_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution,frame: s64,slot: s64,value: %s) -> *void {\n if execution.%s < 0 {\n probe: %s\n base:=cast(*void)*probe\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n", helper, typ, layoutField, typ, typ)
	c.managedLayoutFields(&b, t, "probe", "base")
	fmt.Fprintf(&b, " unused GoLayoutEnd(*execution.gc.registry,layout)\n execution.%s=layout\n }\n data:=GoNew(*execution.gc,execution.%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),data)\n GoManagedCopy(data,cast(*void)*value,cast(s64)size_of(%s))\n return data\n}\n", layoutField, layoutField, typ)
	c.active.externs = append(c.active.externs, b.String())
	return fmt.Sprintf("%s(__go_execution,__go_frame,%d,%s)", helper, c.managedSlot(), value)
}

// Synthetic references let ordinary checked conversions operate on packet
// projections without mutating any authored AST or generated-Go recovery.
func (c *converter) managedResultReference(t types.Type, value string, node ast.Node) ast.Expr {
	id := &ast.Ident{Name: c.fresh("go_result_ref_"), NamePos: node.Pos()}
	obj := types.NewVar(node.Pos(), c.pkg, id.Name, t)
	c.info.Uses[id] = obj
	c.info.Types[id] = types.TypeAndValue{Type: t}
	c.bindings[obj] = binding{name: value}
	return id
}

func (c *converter) managedTupleConvert(exp ast.Expr, want *types.Tuple) string {
	actual, ok := c.info.TypeOf(exp).(*types.Tuple)
	if !ok || actual.Len() != want.Len() {
		return c.fail(exp, "result packet needs checked matching arity")
	}
	source := c.managedRoot(c.expr(exp), actual)
	if types.Identical(actual, want) {
		return source
	}
	helper := c.fresh("GoManagedConvertResults_")
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (__go_execution: *GoManagedExecution,__go_frame:s64,values:%s) -> %s {\n result: %s\n", helper, c.typename(actual, exp), c.typename(want, exp), c.typename(want, exp))
	for i := 0; i < want.Len(); i++ {
		ref := c.managedResultReference(actual.At(i).Type(), c.managedResultProjection(actual, "values", i, exp), exp)
		fmt.Fprintf(&b, " result.value_%d=%s\n", i, c.managedResultStoredValue(want.At(i).Type(), c.exprAs(ref, want.At(i).Type()), exp))
	}
	b.WriteString(" return result\n}\n")
	c.active.externs = append(c.active.externs, b.String())
	return c.managedRoot(helper+"(__go_execution,__go_frame,"+source+")", want)
}

func (c *converter) managedResultsReturn(s *ast.ReturnStmt, out io.Writer, depth int) bool {
	tuple, ok := c.resultType.(*types.Tuple)
	if !ok || c.managed == nil || c.active.generated {
		return false
	}
	if len(s.Results) == 1 {
		if _, ok := c.info.TypeOf(s.Results[0]).(*types.Tuple); ok {
			writeLine(out, depth, "return "+c.exprAs(s.Results[0], tuple))
			return true
		}
	}
	if len(s.Results) != tuple.Len() {
		c.fail(s, "multiple result return requires checked explicit values")
		return true
	}
	// Save every result in order. Earlier roots stay live while later values
	// allocate, and all evaluations precede the callee's deferred cleanup.
	values := make([]string, tuple.Len())
	for i, exp := range s.Results {
		values[i] = c.fresh("go_return_value_")
		writeLine(out, depth, values[i]+": "+c.typename(tuple.At(i).Type(), exp)+" = "+c.exprAs(exp, tuple.At(i).Type()))
	}
	packet := c.fresh("go_return_packet_")
	writeLine(out, depth, packet+": "+c.typename(tuple, s))
	for i, value := range values {
		writeLine(out, depth, fmt.Sprintf("%s.value_%d=%s", packet, i, c.managedResultStoredValue(tuple.At(i).Type(), value, s)))
	}
	writeLine(out, depth, "return "+packet)
	return true
}

func (c *converter) managedSaveOperand(exp ast.Expr, out io.Writer, depth int) string {
	name := c.fresh("go_assignment_operand_")
	t := c.info.TypeOf(exp)
	writeLine(out, depth, name+": "+c.typename(t, exp)+" = "+c.exprAs(exp, t))
	return name
}

// Capture evaluated operands, leaving the final index/dereference until stores.
// Array and record variables retain their addresses; slice headers and pointer
// operands retain the original storage even if another target rebinds them.
func (c *converter) managedAssignmentTarget(exp ast.Expr, out io.Writer, depth int) string {
	return c.nativeAssignmentTarget(exp, out, depth, false)
}

func (c *converter) nativeAssignmentTarget(exp ast.Expr, out io.Writer, depth int, deferred bool) string {
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		return c.expr(e)
	case *ast.StarExpr:
		return "(" + c.nativeCheckedPointer(c.nativeAssignmentOperand(e.X, out, depth, deferred), c.info.TypeOf(e.X), e) + ").*"
	case *ast.IndexExpr:
		var base string
		switch t := c.info.TypeOf(e.X).Underlying().(type) {
		case *types.Slice:
			base = c.nativeAssignmentOperand(e.X, out, depth, deferred)
		case *types.Array:
			if star, ok := ast.Unparen(e.X).(*ast.StarExpr); ok {
				base = c.managedSaveOperand(star.X, out, depth)
				index := c.managedSaveOperand(e.Index, out, depth)
				return c.nativeArrayIndex(base, index, c.info.TypeOf(star.X), c.info.TypeOf(e.Index), e)
			}
			target := c.nativeAssignmentTarget(e.X, out, depth, deferred)
			base = c.fresh("go_assignment_array_")
			pointer := types.NewPointer(c.info.TypeOf(e.X))
			if deferred {
				base = "*(" + target + ")"
			} else {
				writeLine(out, depth, base+" := "+c.managedRoot("*("+target+")", pointer))
			}
			base = "(" + base + ").*"
		case *types.Pointer:
			if _, ok := t.Elem().Underlying().(*types.Array); !ok {
				return c.fail(e, "multiple assignment requires checked array indexing")
			}
			base = c.nativeAssignmentOperand(e.X, out, depth, deferred)

		default:
			return c.fail(e, "multiple assignment map targets require a checked map store contract")
		}
		index := c.managedSaveOperand(e.Index, out, depth)
		if nativeSliceType(c.info.TypeOf(e.X)) != nil {
			if c.managed == nil {
				return "(" + base + ")[" + index + "]"
			}
			return c.nativeSliceIndexValue(base, index, c.info.TypeOf(e.X), c.info.TypeOf(e.Index), e)
		}
		if _, pointer := c.info.TypeOf(e.X).Underlying().(*types.Pointer); pointer {
			return c.nativeArrayIndex(base, index, c.info.TypeOf(e.X), c.info.TypeOf(e.Index), e)
		}
		return c.nativeArrayIndex("*("+base+")", index, types.NewPointer(c.info.TypeOf(e.X)), c.info.TypeOf(e.Index), e)
	case *ast.SelectorExpr:
		sel := c.info.Selections[e]
		if sel == nil {
			return c.expr(e)
		}
		if sel.Kind() != types.FieldVal {
			return c.fail(e, "multiple assignment requires a checked field target")
		}
		t := c.info.TypeOf(e.X)
		var base string
		if _, ok := t.Underlying().(*types.Pointer); ok {
			if _, selection := ast.Unparen(e.X).(*ast.SelectorExpr); deferred && selection {
				base = c.nativeAssignmentTarget(e.X, out, depth, deferred)
			} else {
				base = c.nativeAssignmentOperand(e.X, out, depth, deferred)
			}
		} else {
			target := c.nativeAssignmentTarget(e.X, out, depth, deferred)
			base = c.fresh("go_assignment_record_")
			t = types.NewPointer(t)
			if deferred {
				base = "*(" + target + ")"
			} else {
				writeLine(out, depth, base+" := "+c.managedRoot("*("+target+")", t))
			}
		}
		for i, index := range sel.Index() {
			base, t = c.selectedPath(base, t, []int{index}, e)
			if !deferred && i < len(sel.Index())-1 {
				if _, pointer := t.Underlying().(*types.Pointer); pointer {
					saved := c.fresh("go_assignment_embedded_")
					writeLine(out, depth, saved+": "+c.typename(t, e)+" = "+c.managedRoot(base, t))
					base = saved
				}
			}
		}
		return base
	}
	return c.fail(exp, "multiple assignment needs a checked addressable target")
}

func (c *converter) managedResultsBinding(lhs, rhs []ast.Expr, out io.Writer, depth int) bool {
	if c.managed == nil || c.active.generated || len(lhs) < 2 {
		return false
	}
	var tuple *types.Tuple
	var lookup *ast.IndexExpr
	if len(rhs) == 1 {
		if index, ok := ast.Unparen(rhs[0]).(*ast.IndexExpr); ok && nativeMapType(c.info.TypeOf(index.X)) != nil {
			lookup = index
			tuple = mapLookupTuple(nativeMapType(c.info.TypeOf(index.X)), index)
		}
	}
	if len(rhs) == 1 && lookup == nil {
		// Only function calls use the result-packet ABI. go/types also gives
		// comma-ok assertions, map reads and channel receives tuple types.
		if _, call := ast.Unparen(rhs[0]).(*ast.CallExpr); !call {
			return false
		}
		tuple, _ = c.info.TypeOf(rhs[0]).(*types.Tuple)
	}
	if tuple == nil && len(rhs) != len(lhs) {
		return false
	}
	if tuple != nil && tuple.Len() != len(lhs) {
		c.fail(rhs[0], "multiple result binding requires checked matching arity")
		return true
	}
	if c.managed.frame == nil {
		c.fail(rhs[0], "multiple result bindings require an owned execution context")
		return true
	}
	targets := make([]string, len(lhs))
	for i, target := range lhs {
		if id := ident(target); id != nil {
			if id.Name != "_" {
				targets[i] = c.expr(id)
			}
		} else {
			targets[i] = c.managedAssignmentTarget(target, out, depth)
		}
	}
	values := make([]string, len(lhs))
	if tuple != nil {
		packet := c.fresh("go_results_packet_")
		value := ""
		if lookup != nil {
			value = c.managedMapLookup(lookup, true)
		} else {
			value = c.exprAs(rhs[0], tuple)
		}
		writeLine(out, depth, packet+" := "+value)
		for i, target := range lhs {
			want := c.info.TypeOf(target)
			if want == nil {
				want = tuple.At(i).Type()
			}
			ref := c.managedResultReference(tuple.At(i).Type(), c.managedResultProjection(tuple, packet, i, rhs[0]), rhs[0])
			values[i] = c.fresh("go_result_value_")
			writeLine(out, depth, values[i]+": "+c.typename(want, target)+" = "+c.exprAs(ref, want))
		}
	} else {
		for i, exp := range rhs {
			want := c.info.TypeOf(lhs[i])
			if want == nil {
				want = types.Default(c.info.TypeOf(exp))
			}
			values[i] = c.fresh("go_assignment_value_")
			writeLine(out, depth, values[i]+": "+c.typename(want, exp)+" = "+c.exprAs(exp, want))
		}
	}
	for i, target := range lhs {
		if id := ident(target); id != nil {
			if id.Name == "_" {
				continue
			}
			obj := c.object(id)
			if c.info.Defs[id] != nil {
				if c.managedHeapBind(obj, values[i], out, depth) {
					continue
				}
				writeLine(out, depth, c.ref(obj)+": "+c.typename(obj.Type(), id)+" = "+values[i])
				continue
			}
		}
		writeLine(out, depth, targets[i]+" = "+values[i])
	}
	return true
}

func (c *converter) managedTupleArguments(call *ast.CallExpr) (string, bool) {
	if c.managed == nil || c.active.generated || len(call.Args) != 1 {
		return "", false
	}
	tuple, ok := c.info.TypeOf(call.Args[0]).(*types.Tuple)
	if !ok || tuple.Len() < 2 {
		return "", false
	}
	callable := c.info.TypeOf(call.Fun)
	if callable == nil {
		return c.fail(call, "tuple arguments require a checked callable type"), true
	}
	sig, ok := callable.Underlying().(*types.Signature)
	if !ok {
		return c.fail(call, "tuple arguments require a checked callable signature"), true
	}
	helper := c.fresh("GoManagedTupleCall_")
	params := []string{"__go_execution: *GoManagedExecution", "__go_frame: s64"}
	args := []string{"__go_execution", "__go_frame"}
	clone := *call
	clone.Args = make([]ast.Expr, tuple.Len())
	for i := range clone.Args {
		clone.Args[i] = c.managedResultReference(tuple.At(i).Type(), c.managedResultProjection(tuple, "values", i, call), call)
	}
	c.info.Types[&clone] = c.info.Types[call]
	var invoke string
	if selector, ok := ast.Unparen(call.Fun).(*ast.SelectorExpr); ok && c.info.Selections[selector] != nil && c.info.Selections[selector].Kind() != types.FieldVal {
		selection := c.info.Selections[selector]
		fn := selection.Obj().(*types.Func)
		receiverType := selection.Recv()
		methodExpression := selection.Kind() == types.MethodExpr
		methodArgs := clone
		receiver := ""
		if methodExpression {
			receiver = c.exprAs(clone.Args[0], receiverType)
			methodArgs.Args = clone.Args[1:]
		} else {
			receiver = c.exprAs(selector.X, receiverType)
		}
		callee := ""
		methodSig := fn.Type().(*types.Signature)
		if _, inter := receiverType.Underlying().(*types.Interface); inter {
			callee, _ = c.managedInterfaceInvoker(selection, call)
		} else {
			if !c.localPackage(fn.Pkg()) {
				return c.fail(call, "external tuple method %s requires a typed native method binding", fn.Name()), true
			}
			receiverType = methodSig.Recv().Type()
			if methodExpression {
				receiver = c.managedRoot(c.selectedReceiver(c.managedResultProjection(tuple, "values", 0, call), selection, call), receiverType)
			} else {
				receiver = c.managedRoot(c.selectedReceiver(c.expr(selector.X), selection, call), receiverType)
			}
			callee = c.ref(fn)
		}
		if c.err != nil {
			return "", true
		}
		boundReceiver := receiver
		if !methodExpression {
			params = append(params, "receiver: "+c.typename(receiverType, call))
			args = append(args, receiver)
			boundReceiver = "receiver"
		}
		expanded := []string{"__go_execution", boundReceiver}
		if methodSig.Variadic() {
			expanded = append(expanded, c.variadicArguments(&methodArgs, methodSig)...)
		} else {
			for i, exp := range methodArgs.Args {
				expanded = append(expanded, c.exprAs(exp, methodSig.Params().At(i).Type()))
			}
		}
		invoke = callee + "(" + strings.Join(expanded, ",") + ")"
	} else if id := ident(call.Fun); id != nil {
		if _, direct := c.object(id).(*types.Func); direct {
			invoke = c.call(&clone)
		}
	}
	if invoke == "" {
		if _, symbol := c.foreignSymbol(call.Fun); symbol != "" {
			invoke = c.call(&clone)
		} else {
			typ := c.info.TypeOf(call.Fun)
			params = append(params, "function: "+c.typename(typ, call))
			args = append(args, c.exprAs(call.Fun, typ))
			invoke = c.managedInvokeValue(&clone, "function", sig)
		}
	}
	if c.err != nil {
		return "", true
	}
	params = append(params, "values: "+c.typename(tuple, call))
	args = append(args, c.exprAs(call.Args[0], tuple))
	result, prefix := "", ""
	if sig.Results().Len() > 0 {
		t := types.Type(sig.Results())
		if sig.Results().Len() == 1 {
			t = sig.Results().At(0).Type()
		}
		result = " -> " + c.typename(t, call)
		prefix = "return "
	}
	c.active.externs = append(c.active.externs, helper+" :: ("+strings.Join(params, ",")+")"+result+" {"+prefix+invoke+"}\n")
	return helper + "(" + strings.Join(args, ",") + ")", true
}
