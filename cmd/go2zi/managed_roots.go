package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"io"
	"strings"
)

func (c *converter) managedRootWords(t types.Type) int {
	if paths, ok := managedJSONRootPaths(t); ok {
		return len(paths)
	}
	if managedOnceType(t) {
		return 0
	}
	if t == nil {
		return 0
	}
	if managedBuilderType(t) {
		return 2
	}
	switch u := t.Underlying().(type) {
	case *types.Basic:
		if u.Info()&types.IsString != 0 {
			return 1
		}
	case *types.Pointer, *types.Slice, *types.Map, *types.Interface, *types.Signature:
		return 1
	case *types.Tuple:
		n := 0
		for i := 0; i < u.Len(); i++ {
			words := c.managedRootWords(u.At(i).Type())
			if managedResultIndirect(u.At(i).Type()) {
				words = 1
			}
			if words > int(^uint(0)>>1)/8-n {
				c.fail(c.active.file, "managed result roots exceed representable size")
				return 0
			}
			n += words
		}
		return n
	case *types.Struct:
		n := 0
		for i := 0; i < u.NumFields(); i++ {
			words := c.managedRootWords(u.Field(i).Type())
			if words > int(^uint(0)>>1)/8-n {
				c.fail(c.active.file, "managed root layout for %s exceeds the representable byte size", t)
				return 0
			}
			n += words
		}
		return n
	case *types.Array:
		words := c.managedRootWords(u.Elem())
		if words == 0 {
			return 0
		}
		if u.Len() > int64(int(^uint(0)>>1)/8/words) {
			c.fail(c.active.file, "managed root layout for %s exceeds the representable byte size", t)
			return 0
		}
		return int(u.Len()) * words
	}
	return 0
}

func (c *converter) managedRootFields(out io.Writer, t types.Type, value, slot, execution, frame string) {
	if paths, ok := managedJSONRootPaths(t); ok {
		for i, path := range paths {
			word := "cast(*void)(" + value + ")"
			if path != "" {
				word = "GoStringData((" + value + ")" + path + ")"
				if !strings.HasSuffix(path, "raw") && !strings.HasSuffix(path, "indent") && !strings.HasSuffix(path, "prefix") && path != ".source" {
					word = "cast(*void)((" + value + ")" + path + ")"
				}
			}
			fmt.Fprintf(out, " GoFrameSet(*%s.gc,%s,(%s+%d)*cast(s64)size_of(usize),%s)\n", execution, frame, slot, i, word)
		}
		return
	}
	if managedOnceType(t) {
		return
	}
	if managedBuilderType(t) {
		fmt.Fprintf(out, " GoFrameSet(*%s.gc,%s,(%s)*cast(s64)size_of(usize),(%s).addr)\n", execution, frame, slot, value)
		fmt.Fprintf(out, " GoFrameSet(*%s.gc,%s,(%s+1)*cast(s64)size_of(usize),(%s).buf.data)\n", execution, frame, slot, value)
		return
	}
	word := ""
	switch u := t.Underlying().(type) {
	case *types.Basic:
		if u.Info()&types.IsString != 0 {
			word = "GoStringData(" + value + ")"
		}
	case *types.Pointer, *types.Map:
		word = "cast(*void)(" + value + ")"
	case *types.Slice:
		word = "(cast(**void)*(" + value + ")).*"
	case *types.Signature:
		word = "(" + value + ").env"
	case *types.Interface:
		word = "(" + value + ").data"
	case *types.Tuple:
		offset := 0
		for i := 0; i < u.Len(); i++ {
			field := fmt.Sprintf("(%s).value_%d", value, i)
			position := fmt.Sprintf("(%s + %d)", slot, offset)
			if managedResultIndirect(u.At(i).Type()) {
				fmt.Fprintf(out, " GoFrameSet(*%s.gc,%s,(%s)*cast(s64)size_of(usize),%s)\n", execution, frame, position, field)
				offset++
			} else {
				c.managedRootFields(out, u.At(i).Type(), field, position, execution, frame)
				offset += c.managedRootWords(u.At(i).Type())
			}
		}
	case *types.Struct:
		offset := 0
		for i := 0; i < u.NumFields(); i++ {
			field := u.Field(i)
			c.managedRootFields(out, field.Type(), "("+value+")."+c.field(field), fmt.Sprintf("(%s + %d)", slot, offset), execution, frame)
			offset += c.managedRootWords(field.Type())
		}
	case *types.Array:
		words := c.managedRootWords(u.Elem())
		if words == 0 || u.Len() == 0 {
			return
		}
		index := c.fresh("go_root_index_")
		fmt.Fprintf(out, " for %s: cast(s64)0..%d {\n", index, u.Len()-1)
		c.managedRootFields(out, u.Elem(), value+"["+index+"]", fmt.Sprintf("(%s + %s * %d)", slot, index, words), execution, frame)
		fmt.Fprintln(out, " }")
	}
	if word != "" {
		fmt.Fprintf(out, " GoFrameSet(*%s.gc, %s, (%s) * cast(s64)size_of(usize), %s)\n", execution, frame, slot, word)
	}
}

func (c *converter) managedRoot(text string, t types.Type) string {
	if c.managed == nil || c.managed.frame == nil {
		return text
	}
	words := c.managedRootWords(t)
	if words == 0 {
		return text
	}
	slot := c.managedReserve(words)
	if basic, ok := t.Underlying().(*types.Basic); ok && basic.Info()&types.IsString != 0 {
		return fmt.Sprintf("GoManagedRootString(__go_execution, __go_frame, %d, %s)", slot, text)
	}
	name := c.fresh("GoManagedRootValue_")
	typ := c.typename(t, c.active.file)
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: %s) -> %s {\n", name, typ, typ)
	c.managedRootFields(&body, t, "value", "slot", "execution", "frame")
	fmt.Fprintln(&body, " return value\n}")
	c.active.externs = append(c.active.externs, body.String())
	return fmt.Sprintf("%s(__go_execution, __go_frame, %d, %s)", name, slot, text)
}

func (c *converter) managedBinding(obj types.Object, out io.Writer) {
	if obj == nil || obj.Name() == "_" {
		return
	}
	words := c.managedRootWords(obj.Type())
	if words == 0 {
		return
	}
	slot, ok := c.managed.frame.bindings[obj]
	if !ok {
		slot = c.managedReserve(words)
		c.managed.frame.bindings[obj] = slot
	}
	c.managedRootFields(out, obj.Type(), c.ref(obj), fmt.Sprint(slot), "__go_execution", "__go_frame")
}

func (c *converter) managedAssignmentRoot(exp ast.Expr) types.Object {
	switch e := ast.Unparen(exp).(type) {
	case *ast.Ident:
		return c.object(e)
	case *ast.SelectorExpr:
		return c.managedAssignmentRoot(e.X)
	case *ast.IndexExpr:
		return c.managedAssignmentRoot(e.X)
	case *ast.StarExpr:
		return c.managedAssignmentRoot(e.X)
	}
	return nil
}

func (c *converter) managedReserve(words int) int {
	slot := c.managed.frame.slots
	if words < 0 || words > int(^uint(0)>>1)/8-slot {
		c.fail(c.active.file, "managed frame roots exceed the representable byte size")
		return 0
	}
	c.managed.frame.slots += words
	return slot
}
