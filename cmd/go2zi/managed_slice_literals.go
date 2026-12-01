package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
	"math"
	"strings"
)

// Allocate and root the backing storage before evaluating the elements. Each
// nonallocating store publishes one element to the traced array before the next
// element can allocate. Nested store calls retain source order without adding
// one helper parameter (or a new argument-count bound) per literal element.
func (c *converter) managedSliceLiteral(literal *ast.CompositeLit, typ types.Type, slice *types.Slice) string {
	if c.managed == nil || c.managed.frame == nil {
		return c.fail(literal, "slice literals require an owned execution context")
	}
	if _, nested := slice.Elem().Underlying().(*types.Slice); nested {
		return c.fail(literal, "nested Go slice literals need a checked nested slice element representation")
	}
	var indexes []int64
	var values []ast.Expr
	var next, length int64
	for _, element := range literal.Elts {
		if keyed, ok := element.(*ast.KeyValueExpr); ok {
			var valid bool
			next, valid = intValue(c, keyed.Key)
			if !valid {
				return c.fail(keyed.Key, "slice literal index is not a checked integer constant")
			}
			element = keyed.Value
		}
		if next < 0 || next == math.MaxInt64 {
			return c.fail(element, "slice literal length exceeds representable storage")
		}
		indexes = append(indexes, next)
		values = append(values, element)
		next++
		if next > length {
			length = next
		}
	}
	desc := c.managedType(slice.Elem(), literal)
	elementType := c.typename(slice.Elem(), literal)
	sliceType := c.typename(typ, literal)
	if c.err != nil {
		return ""
	}
	begin := c.fresh("GoManagedSliceLiteral_")
	var body strings.Builder
	fmt.Fprintf(&body, "%s :: (execution: *GoManagedExecution, frame: s64, slot: s64) -> %s {\n", begin, sliceType)
	fmt.Fprintf(&body, " data := cast(*%s)GoNewElements(*execution.gc,(%s).layout,%d)\n GoFrameSet(*execution.gc,frame,slot*cast(s64)size_of(usize),cast(*void)data)\n return data[:%d]\n}\n", elementType, c.managedDescriptor(desc, "execution"), length, length)
	c.active.externs = append(c.active.externs, body.String())
	text := fmt.Sprintf("%s(__go_execution,__go_frame,%d)", begin, c.managedSlot())
	if len(values) == 0 {
		return text
	}
	store := c.fresh("GoManagedSliceElement_")
	body.Reset()
	fmt.Fprintf(&body, "%s :: (values: %s, index: isize, value: %s) -> %s {\n data:=cast(*%s)(cast(**void)*values).*\n GoManagedCopy(cast(*void)*data[index],cast(*void)*value,cast(s64)size_of(%s))\n return values\n}\n", store, sliceType, elementType, sliceType, elementType, elementType)
	c.active.externs = append(c.active.externs, body.String())
	for i, element := range values {
		text = fmt.Sprintf("%s(%s,%d,%s)", store, text, indexes[i], c.exprAs(element, slice.Elem()))
	}
	return text
}

// Slice nilness is the backing pointer, independent of its element count.
func (c *converter) managedSliceNil(e *ast.BinaryExpr) (string, bool) {
	if c.managed == nil || c.active.generated || (e.Op != token.EQL && e.Op != token.NEQ) {
		return "", false
	}
	value := e.X
	if c.info.TypeOf(e.Y) != types.Typ[types.UntypedNil] {
		if c.info.TypeOf(e.X) != types.Typ[types.UntypedNil] {
			return "", false
		}
		value = e.Y
	}
	typ := c.info.TypeOf(value)
	if _, slice := typ.Underlying().(*types.Slice); !slice {
		return "", false
	}
	helper := c.fresh("GoManagedSliceNil_")
	c.active.externs = append(c.active.externs, helper+" :: (value: "+c.typename(typ, e)+") -> bool {return (cast(**void)*value).* == null}")
	text := helper + "(" + c.exprAs(value, typ) + ")"
	if e.Op == token.NEQ {
		text = "!(" + text + ")"
	}
	return text, true
}
