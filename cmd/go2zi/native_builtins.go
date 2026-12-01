package main

import (
	"fmt"
	"go/ast"
	"go/types"
	"strings"
)

// The checked result type is the common operand type selected by Go. Passing
// every operand to a typed helper evaluates it once before any comparisons;
// expanding min/max into a conditional expression could skip or repeat effects.
func (c *converter) nativeMinMax(e *ast.CallExpr, operation string) string {
	if value := c.info.Types[e].Value; value != nil {
		if text := constText(value); text != "" {
			return text
		}
	}
	result := c.info.TypeOf(e)
	basic, ok := result.Underlying().(*types.Basic)
	if !ok || basic.Info()&types.IsInteger == 0 {
		return c.fail(e, "Go builtin %s requires a checked integer lowering; runtime float NaN/signed-zero and string byte ordering are not implemented", operation)
	}
	typ := c.typename(result, e)
	comparison := "<"
	if operation == "max" {
		comparison = ">"
	}
	var params, args []string
	var body strings.Builder
	body.WriteString("result := value_0;\n")
	for i, arg := range e.Args {
		name := fmt.Sprintf("value_%d", i)
		params = append(params, name+": "+typ)
		args = append(args, c.exprAs(arg, result))
		if i > 0 {
			fmt.Fprintf(&body, "if %s %s result { result = %s }\n", name, comparison, name)
		}
	}
	body.WriteString("return result;\n")
	declaration := " :: (" + strings.Join(params, ", ") + ") -> " + typ + " {\n" + body.String() + "}\n"
	helper := ""
	for _, previous := range c.active.externs {
		if strings.HasSuffix(previous, declaration) {
			helper = strings.TrimSuffix(previous, declaration)
			break
		}
	}
	if helper == "" {
		helper = c.fresh("GoInteger" + camel(operation) + "_")
		c.active.externs = append(c.active.externs, helper+declaration)
	}
	return helper + "(" + strings.Join(args, ", ") + ")"
}
