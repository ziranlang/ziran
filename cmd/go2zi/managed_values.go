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
	if _, ok := expected.Underlying().(*types.Signature); ok && c.info.TypeOf(exp) == types.Typ[types.UntypedNil] {
		typ := c.typename(expected, exp)
		helper := c.fresh("GoManagedNilFunc_")
		c.active.externs = append(c.active.externs, helper+" :: () -> "+typ+" { value: "+typ+"; return value }")
		return helper + "()", true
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
		text := c.expr(exp)
		if types.Identical(actual, expected) || source.Empty() && target.Empty() {
			return text, true
		}
		if target.Empty() {
			return c.managedRoot("GoAnyOf("+text+")", expected), true
		}
		return c.fail(exp, "nonempty interface conversion needs a checked method descriptor"), true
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
	if !target.Empty() {
		return c.fail(exp, "concrete conversion to a nonempty interface needs a checked method descriptor"), true
	}
	actual = types.Default(actual)
	desc := c.managedType(actual, exp)
	typ := c.typename(actual, exp)
	helper := c.fresh("GoManagedBox_")
	slot := c.managedSlot()
	value := c.expr(exp)
	if _, pointer := actual.Underlying().(*types.Pointer); pointer {
		text := fmt.Sprintf("%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: %s) -> GoAny { GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), cast(*void)value); result: GoAny = .{type = *execution.%s, data = cast(*void)value}; return result }", helper, typ, desc)
		c.active.externs = append(c.active.externs, text)
		return fmt.Sprintf("%s(__go_execution, __go_frame, %d, %s)", helper, slot, value), true
	}
	text := fmt.Sprintf("%s :: (execution: *GoManagedExecution, frame: s64, slot: s64, value: %s) -> GoAny {\n box := GoBox(*execution.gc, *execution.%s)\n GoFrameSet(*execution.gc, frame, slot * cast(s64)size_of(usize), box)\n GoManagedCopy(box, cast(*void)*value, cast(s64)size_of(%s))\n result: GoAny = .{type = *execution.%s, data = box}\n return result\n}", helper, typ, desc, typ, desc)
	c.active.externs = append(c.active.externs, text)
	return fmt.Sprintf("%s(__go_execution, __go_frame, %d, %s)", helper, slot, value), true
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
