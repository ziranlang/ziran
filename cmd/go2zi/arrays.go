package main

import (
	"go/ast"
	"go/types"
	"strconv"
	"strings"
)

// Sparse/keyed literals evaluate their explicit values in source order, then
// place them into a zero-initialized fixed array. Passing the values to a typed
// helper keeps that evaluation order even when the keys are out of order.
func (c *converter) placedArrayLiteral(literal *ast.CompositeLit, typ types.Type, array *types.Array) (string, bool) {
	needed := int64(len(literal.Elts)) != array.Len()
	// Prefix pointer types do not form an unambiguous inline T.[...] literal.
	if _, pointer := array.Elem().Underlying().(*types.Pointer); pointer {
		needed = true
	}
	for _, element := range literal.Elts {
		if _, keyed := element.(*ast.KeyValueExpr); keyed {
			needed = true
		}
	}
	if !needed {
		return "", false
	}
	name := c.fresh("GoArrayLiteral_")
	result := c.typename(typ, literal)
	elementType := c.typename(array.Elem(), literal)
	var parameters, stores, arguments []string
	var index int64
	for i, element := range literal.Elts {
		if keyed, ok := element.(*ast.KeyValueExpr); ok {
			var valid bool
			index, valid = intValue(c, keyed.Key)
			if !valid {
				return c.fail(keyed.Key, "array literal index is not a checked integer constant"), true
			}
			element = keyed.Value
		}
		parameter := "element_" + strconv.Itoa(i)
		parameters = append(parameters, parameter+": "+elementType)
		stores = append(stores, "    result["+strconv.FormatInt(index, 10)+"] = "+parameter+";")
		arguments = append(arguments, c.exprAs(element, array.Elem()))
		index++
	}
	declaration := name + " :: (" + strings.Join(parameters, ", ") + ") -> " + result + " {\n    result: " + result + ";\n"
	if len(stores) != 0 {
		declaration += strings.Join(stores, "\n") + "\n"
	}
	declaration += "    return result;\n}"
	c.active.externs = append(c.active.externs, declaration)
	return name + "(" + strings.Join(arguments, ", ") + ")", true
}
