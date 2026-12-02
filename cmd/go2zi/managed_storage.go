package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"io"
	"strings"
)

func (c *converter) managedFindHeap(body *ast.BlockStmt) map[types.Object]bool {
	result := make(map[types.Object]bool)
	// An address through a slice or pointer belongs to its existing backing
	// object. Only inline array/record storage requires lifting the local.
	var addressRoot func(ast.Expr) types.Object
	addressRoot = func(exp ast.Expr) types.Object {
		switch e := ast.Unparen(exp).(type) {
		case *ast.Ident:
			return c.object(e)
		case *ast.SelectorExpr:
			if _, pointer := c.info.TypeOf(e.X).Underlying().(*types.Pointer); !pointer {
				return addressRoot(e.X)
			}
		case *ast.IndexExpr:
			if _, array := c.info.TypeOf(e.X).Underlying().(*types.Array); array {
				return addressRoot(e.X)
			}
		}
		return nil
	}
	mark := func(e ast.Expr) {
		obj, ok := addressRoot(e).(*types.Var)
		if ok && !c.packageObject(obj) {
			result[obj] = true
		}
	}
	ast.Inspect(body, func(n ast.Node) bool {
		if lit, ok := n.(*ast.FuncLit); ok {
			for _, capture := range c.managedCaptures(lit) {
				result[capture] = true
			}
		}
		if view, ok := n.(*ast.SliceExpr); ok {
			if _, array := c.info.TypeOf(view.X).Underlying().(*types.Array); array {
				mark(view.X)
			}
		}
		if u, ok := n.(*ast.UnaryExpr); ok && u.Op == token.AND {
			mark(u.X)
		}
		if e, ok := n.(*ast.SelectorExpr); ok {
			sel := c.info.Selections[e]
			if sel != nil && sel.Kind() != types.FieldVal {
				if fn, ok := sel.Obj().(*types.Func); ok {
					if _, pointer := fn.Type().(*types.Signature).Recv().Type().(*types.Pointer); pointer {
						if _, actualPointer := c.info.TypeOf(e.X).Underlying().(*types.Pointer); !actualPointer && sel.Kind() == types.MethodVal {
							mark(e.X)
						}
					}
				}
			}
		}
		return true
	})
	return result
}

func (c *converter) managedLayoutFields(out io.Writer, t types.Type, value, base string) {
	if paths, ok := managedJSONRootPaths(t); ok {
		for _, path := range paths {
			fmt.Fprintf(out, " GoLayoutPointer(*execution.gc.registry,layout,cast(s64)(cast(usize)(cast(*void)*(%s)%s)-cast(usize)%s))\n", value, path, base)
		}
		return
	}
	if managedOnceType(t) {
		return
	}
	if managedBuilderType(t) {
		for _, field := range []string{"addr", "buf.data"} {
			fmt.Fprintf(out, " GoLayoutPointer(*execution.gc.registry,layout,cast(s64)(cast(usize)(cast(*void)*(%s).%s)-cast(usize)%s))\n", value, field, base)
		}
		return
	}
	address := ""
	switch u := t.Underlying().(type) {
	case *types.Basic:
		if u.Info()&types.IsString != 0 {
			address = "cast(*void)*(" + value + ")"
		}
	case *types.Pointer, *types.Slice, *types.Map:
		address = "cast(*void)*(" + value + ")"
	case *types.Signature:
		address = "cast(*void)*(" + value + ").env"
	case *types.Interface:
		address = "cast(*void)*(" + value + ").data"
	case *types.Struct:
		for i := 0; i < u.NumFields(); i++ {
			field := u.Field(i)
			c.managedLayoutFields(out, field.Type(), "("+value+")."+c.field(field), base)
		}
	case *types.Array:
		if c.managedRootWords(u.Elem()) == 0 || u.Len() == 0 {
			return
		}
		index := c.fresh("go_layout_index_")
		fmt.Fprintf(out, " for %s: cast(s64)0..%d {\n", index, u.Len()-1)
		c.managedLayoutFields(out, u.Elem(), value+"["+index+"]", base)
		fmt.Fprintln(out, " }")
	}
	if address != "" {
		fmt.Fprintf(out, " GoLayoutPointer(*execution.gc.registry, layout, cast(s64)(cast(usize)(%s) - cast(usize)%s))\n", address, base)
	}
}

func (c *converter) managedHeapBind(obj types.Object, value string, out io.Writer, depth int) bool {
	if c.managed == nil || c.managed.frame == nil || !c.managed.frame.heap[obj] {
		return false
	}
	typ := c.typename(obj.Type(), c.active.file)
	name := c.fresh("go_managed_cell_")
	helper := c.fresh("GoManagedCell_")
	layoutField := c.fresh("cell_layout_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var b strings.Builder
	param, arg := "", ""
	if value != "" {
		param = ", value: " + typ
		arg = ", " + value
	}
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution, frame: s64, slot: s64%s) -> *%s {\n if execution.%s < 0 {\n probe: %s\n base := cast(*void)*probe\n layout := GoLayoutBegin(*execution.gc.registry, cast(s64)size_of(%s), cast(s64)size_of(usize))\n", helper, param, typ, layoutField, typ, typ)
	c.managedLayoutFields(&b, obj.Type(), "probe", "base")
	fmt.Fprintf(&b, " unused GoLayoutEnd(*execution.gc.registry, layout)\n execution.%s = layout\n }\n data := cast(*%s)GoNew(*execution.gc, execution.%s)\n GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), cast(*void)data)\n", layoutField, typ, layoutField)
	if value != "" {
		fmt.Fprintf(&b, " GoManagedCopy(cast(*void)data, cast(*void)*value, cast(s64)size_of(%s))\n", typ)
	}
	fmt.Fprintln(&b, " return data\n}")
	c.active.externs = append(c.active.externs, b.String())
	writeLine(out, depth, fmt.Sprintf("%s := %s(__go_execution, __go_frame, %d%s)", name, helper, c.managedSlot(), arg))
	bind := c.bindings[obj]
	bind.name = "(" + name + ").*"
	c.bindings[obj] = bind
	if c.managed.cells == nil {
		c.managed.cells = make(map[types.Object]bool)
	}
	c.managed.cells[obj] = true
	return true
}

func (c *converter) managedRead(exp ast.Expr, value string) string {
	if c.managed == nil || !c.info.Types[exp].Addressable() {
		return value
	}
	obj := c.managedAssignmentRoot(exp)
	cell := c.managed.cells[obj]
	if obj != nil {
		if _, ok := obj.Type().Underlying().(*types.Pointer); ok {
			cell = true
		}
	}
	if !cell {
		return value
	}

	switch ast.Unparen(exp).(type) {
	case *ast.Ident, *ast.SelectorExpr, *ast.IndexExpr, *ast.StarExpr:
	default:
		return value
	}
	t := c.info.TypeOf(exp)
	if c.managedRootWords(t) == 0 {
		return value
	}
	typ := c.typename(t, exp)
	helper := c.fresh("GoManagedRead_")
	c.active.externs = append(c.active.externs, helper+" :: (source: *void) -> "+typ+" { value: "+typ+"; GoManagedCopy(cast(*void)*value,source,cast(s64)size_of("+typ+")); return value }")
	return helper + "(cast(*void)*(" + value + "))"
}

func (c *converter) managedNew(call *ast.CallExpr) string {
	if len(call.Args) != 1 {
		return c.fail(call, "native new requires one checked operand")
	}
	result, ok := types.Unalias(c.info.TypeOf(call)).(*types.Pointer)
	if !ok {
		return c.fail(call, "native new requires a checked pointer result")
	}
	allocated := result.Elem()
	typ := c.typename(allocated, call)
	pointer := c.typename(c.info.TypeOf(call), call)
	parameter, argument := "", ""
	if !c.info.Types[call.Args[0]].IsType() {
		parameter = ", value: " + typ
		argument = "," + c.managedRoot(c.exprAs(call.Args[0], allocated), allocated)
	}
	helper := c.fresh("GoManagedNew_")
	layoutField := c.fresh("new_layout_")
	c.managed.frames = append(c.managed.frames, layoutField)
	var b strings.Builder
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution, frame: s64, slot: s64%s) -> %s {\n if execution.%s < 0 {\n probe: %s\n base:=cast(*void)*probe\n layout:=GoLayoutBegin(*execution.gc.registry,cast(s64)size_of(%s),cast(s64)size_of(usize))\n", helper, parameter, pointer, layoutField, typ, typ)
	c.managedLayoutFields(&b, allocated, "probe", "base")
	fmt.Fprintf(&b, " unused GoLayoutEnd(*execution.gc.registry,layout)\n execution.%s=layout\n }\n data:=GoNew(*execution.gc,execution.%s)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),data)\n", layoutField, layoutField)
	if parameter != "" {
		fmt.Fprintf(&b, " GoManagedCopy(data,cast(*void)*value,cast(s64)size_of(%s))\n", typ)
	}
	fmt.Fprintf(&b, " return cast(%s)data\n}\n", pointer)
	c.active.externs = append(c.active.externs, b.String())
	return fmt.Sprintf("%s(__go_execution,__go_frame,%d%s)", helper, c.managedSlot(), argument)
}
