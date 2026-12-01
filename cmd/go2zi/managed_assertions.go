package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"io"
	"strings"
)

// A result packet keeps comma-ok evaluation separate from simultaneous binding.
// The source is evaluated once; failed assertions retain the target zero value.
func (c *converter) managedAssertion(e *ast.TypeAssertExpr, commaOK bool) string {
	if c.managed == nil || c.active.generated || c.managed.frame == nil || e.Type == nil {
		return c.fail(e, "type assertion requires a checked managed execution context")
	}
	actual, expected := c.info.TypeOf(e.X), c.info.TypeOf(e.Type)
	source := c.managedRoot(c.exprAs(e.X, actual), actual)
	if inter, ok := actual.Underlying().(*types.Interface); ok && !inter.Empty() {
		source = "GoAnyOf(" + source + ")"
	}
	inter, isInterface := expected.Underlying().(*types.Interface)
	desc := c.managedType(expected, e)
	sourceDesc := c.managedType(actual, e)
	typ := c.typename(expected, e)
	helper := c.fresh("GoManagedAssert_")
	result := typ
	var b strings.Builder
	if commaOK {
		result = c.fresh("GoManagedAssertion_")
		fmt.Fprintf(&b, "%s :: struct { value: %s; ok: bool }\n", result, typ)
	}
	fmt.Fprintf(&b, "%s :: (execution: *GoManagedExecution, source: GoAny) -> %s {\n result: %s\n want:=%s\n", helper, result, result, c.managedDescriptor(desc, "execution"))
	if isInterface {
		if !inter.Empty() {
			if commaOK {
				fmt.Fprintln(&b, " result.value=GoAssertIface(*execution.gc,want,source,*result.ok)")
			} else {
				fmt.Fprintln(&b, " result=GoMustIface(*execution.gc,want,source)")
			}
		} else if commaOK {
			fmt.Fprintln(&b, " if source.type == null {return result}\n result.ok=true\n result.value=source")
		} else {
			// Empty-interface assertions still reject a nil dynamic value.
			fmt.Fprintf(&b, " if source.type == null {unused GoMustIface(*execution.gc,want,source)}\n result=source\n")
		}
	} else {
		if commaOK {
			fmt.Fprintln(&b, " if !GoIsType(source,want) {return result}\n result.ok=true\n data:=source.data")
		} else {
			fmt.Fprintf(&b, " data:=GoMustType(*execution.gc,source,%s,want)\n", c.managedDescriptor(sourceDesc, "execution"))
		}
		target := "result"
		if commaOK {
			target += ".value"
		}
		if _, pointer := expected.Underlying().(*types.Pointer); pointer {
			fmt.Fprintf(&b, " %s=cast(%s)data\n", target, typ)
		} else {
			fmt.Fprintf(&b, " GoManagedCopy(cast(*void)*%s,data,cast(s64)size_of(%s))\n", target, typ)
		}
	}
	fmt.Fprintln(&b, " return result\n}")
	c.active.externs = append(c.active.externs, b.String())
	call := helper + "(__go_execution," + source + ")"
	if !commaOK {
		call = c.managedRoot(call, expected)
	}
	return call
}

func (c *converter) managedAssertionBinding(lhs []ast.Expr, e *ast.TypeAssertExpr, out io.Writer, depth int) {
	for _, target := range lhs {
		if ident(target) == nil {
			c.fail(target, "comma-ok assertion target requires a checked identifier binding")
			return
		}
	}
	packet := c.fresh("go_assertion_result_")
	writeLine(out, depth, packet+" := "+c.managedAssertion(e, true))
	expected := c.info.TypeOf(e.Type)
	value := c.managedRoot(packet+".value", expected)
	// Root the extracted value before a captured-variable cell can allocate.
	saved := c.fresh("go_assertion_value_")
	writeLine(out, depth, saved+" := "+value)
	for i, target := range lhs {
		id := ident(target)
		if id.Name == "_" {
			continue
		}
		obj := c.object(id)
		rhs := saved
		if i == 1 {
			rhs = packet + ".ok"
		}
		if c.info.Defs[id] != nil {
			if c.managedHeapBind(obj, rhs, out, depth) {
				continue
			}
			writeLine(out, depth, c.ref(obj)+": "+c.typename(obj.Type(), id)+" = "+rhs+";")
		} else {
			writeLine(out, depth, c.ref(obj)+" = "+rhs+";")
		}
	}
}
