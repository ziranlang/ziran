package main

import (
	"fmt"
	"go/ast"
	"go/token"
	"go/types"
)

func (c *converter) managedConvert(exp ast.Expr, expected types.Type) (string, bool) {
	if c.managed == nil || expected == nil {
		return "", false
	}
	if managedJSONType(expected) == "*GoJsonOptions" {
		actual := c.info.TypeOf(exp)
		if actual == types.Typ[types.UntypedNil] {
			return "null", true
		}
		if types.Identical(actual, expected) {
			return c.managedRoot(c.expr(exp), expected), true
		}
		return c.fail(exp, "native JSON v2: Options construction requires checked native option constructors"), true
	}
	if managedJSONType(c.info.TypeOf(exp)) == "*GoJsonOptions" {
		if _, ok := expected.Underlying().(*types.Interface); ok {
			return c.fail(exp, "native JSON v2: boxing opaque Options into another interface requires checked concrete option identity"), true
		}
	}
	if !c.active.generated && nativeSliceType(expected) != nil {
		actual := c.info.TypeOf(exp)
		if actual == types.Typ[types.UntypedNil] {
			helper := c.fresh("GoNativeNilSlice_")
			typ := c.typename(expected, exp)
			c.active.externs = append(c.active.externs, helper+" :: () -> "+typ+" {value: "+typ+";return value}\n")
			return helper + "()", true
		}
		if source := nativeSliceType(actual); source != nil && types.Identical(source.Elem(), nativeSliceType(expected).Elem()) {
			return c.managedRoot(c.expr(exp), expected), true
		}
	}
	if tuple, ok := expected.(*types.Tuple); ok && !c.active.generated {
		return c.managedTupleConvert(exp, tuple), true
	}
	if _, ok := expected.Underlying().(*types.Signature); ok && c.info.TypeOf(exp) == types.Typ[types.UntypedNil] {
		typ := c.typename(expected, exp)
		helper := c.fresh("GoManagedNilFunc_")
		c.active.externs = append(c.active.externs, helper+" :: () -> "+typ+" { value: "+typ+"; return value }")
		return helper + "()", true
	}
	// The Go checker has validated assignment/conversion and retains the named
	// type identity. Equal signatures share the traced closure representation.
	if !c.active.generated {
		if signature, ok := expected.Underlying().(*types.Signature); ok {
			if actual := c.info.TypeOf(exp); actual != nil && types.Identical(signature, actual.Underlying()) {
				return c.expr(exp), true
			}
		}
	}
	target, ok := expected.Underlying().(*types.Interface)
	if !ok {
		return "", false
	}
	actual := c.info.TypeOf(exp)
	if actual == nil {
		return "", false
	}
	if source, ok := actual.Underlying().(*types.Interface); ok {
		text := c.managedRoot(c.expr(exp), actual)
		if types.Identical(actual, expected) || source.Empty() && target.Empty() {
			return text, true
		}
		if target.Empty() {
			return c.managedRoot("GoAnyOf("+text+")", expected), true
		}
		if !source.Empty() {
			text = "GoAnyOf(" + text + ")"
		}
		return c.managedInterfaceConversion(text, expected, exp), true
	}
	if c.managed.frame == nil {
		return c.fail(exp, "interface construction requires an owned execution context"), true
	}
	if actual == types.Typ[types.UntypedNil] {
		helper := c.fresh("GoManagedNilInterface_")
		typ := c.typename(expected, exp)
		c.active.externs = append(c.active.externs, helper+" :: () -> "+typ+" { value: "+typ+"; return value }")
		return helper + "()", true
	}
	finish := func(text string) string {
		if !target.Empty() {
			return c.managedInterfaceConversion(text, expected, exp)
		}
		return text
	}
	actual = types.Default(actual)
	desc := c.managedType(actual, exp)
	typ := c.typename(actual, exp)
	helper := c.fresh("GoManagedBox_")
	slot := c.managedSlot()
	value := c.managedRoot(c.managedRead(exp, c.expr(exp)), actual)
	if _, pointer := actual.Underlying().(*types.Pointer); pointer {
		text := fmt.Sprintf("%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: %s) -> GoAny { unused %s; GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), cast(*void)value); result: GoAny = .{type = *execution.%s, data = cast(*void)value}; return result }", helper, typ, c.managedDescriptor(desc, "execution"), desc)
		c.active.externs = append(c.active.externs, text)
		return finish(fmt.Sprintf("%s(__go_execution, __go_frame, %d, %s)", helper, slot, value)), true
	}
	text := fmt.Sprintf("%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: %s) -> GoAny {\n unused %s\n box := GoBox(*execution.gc, *execution.%s)\n GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), box)\n GoManagedCopy(box, cast(*void)*value, cast(s64)size_of(%s))\n result: GoAny = .{type = *execution.%s, data = box}\n return result\n}", helper, typ, c.managedDescriptor(desc, "execution"), desc, typ, desc)
	c.active.externs = append(c.active.externs, text)
	return finish(fmt.Sprintf("%s(__go_execution, __go_frame, %d, %s)", helper, slot, value)), true
}

func (c *converter) managedEquality(e *ast.BinaryExpr) (string, bool) {
	if c.managed == nil || (e.Op != token.EQL && e.Op != token.NEQ) {
		return "", false
	}
	expected := c.info.TypeOf(e.X)
	if _, ok := expected.Underlying().(*types.Interface); !ok {
		expected = c.info.TypeOf(e.Y)
		if _, ok := expected.Underlying().(*types.Interface); !ok {
			return "", false
		}
	}
	if managedJSONType(expected) == "*GoJsonOptions" {
		leftNil := c.info.TypeOf(e.X) == types.Typ[types.UntypedNil]
		rightNil := c.info.TypeOf(e.Y) == types.Typ[types.UntypedNil]
		if !leftNil && !rightNil {
			return c.fail(e, "native JSON v2: comparing non-nil Options requires checked concrete option identity"), true
		}
		return "(" + c.exprAs(e.X, expected) + " " + e.Op.String() + " " + c.exprAs(e.Y, expected) + ")", true
	}
	inter := expected.Underlying().(*types.Interface)
	left, right := c.exprAs(e.X, expected), c.exprAs(e.Y, expected)
	if !inter.Empty() {
		left = "GoAnyOf(" + left + ")"
		right = "GoAnyOf(" + right + ")"
	}
	text := "GoAnyEqual(*__go_execution.gc, " + left + ", " + right + ")"
	if e.Op == token.NEQ {
		text = "!" + text
	}
	return text, true
}
