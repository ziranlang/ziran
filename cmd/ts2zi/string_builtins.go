package main

import (
	"github.com/microsoft/TypeScript/tsc/internal/ast"
)

var stringBuiltinMethods = map[string]bool{
	"charAt":      true,
	"charCodeAt":  true,
	"codePointAt": true,
	"substring":   true,
	"slice":       true,
	"indexOf":     true,
	"lastIndexOf": true,
	"includes":    true,
	"startsWith":  true,
	"endsWith":    true,
	"at":          true,
	"repeat":      true,
	"padStart":    true,
	"padEnd":      true,
	"trim":        true,
	"trimStart":   true,
	"trimEnd":     true,
	"toUpperCase": true,
	"toLowerCase": true,
	"concat":      true,
	"replace":     true,
}

func (l *lowerer) stringBuiltinCall(node *ast.Node, keepTag bool) (string, bool) {
	if l.err != nil {
		return "", false
	}
	call := node.AsCallExpression()
	if call.Expression.Kind != ast.KindPropertyAccessExpression {
		return "", false
	}
	property := call.Expression.AsPropertyAccessExpression()
	name := property.Name().Text()
	if !stringBuiltinMethods[name] {
		return "", false
	}
	if preludeInjectedSources([]string{l.file.FileName().AsString()}) != nil {
		return l.preludeByteCharCodeAt(node, name)
	}
	if node.Flags&ast.NodeFlagsOptionalChain != 0 || property.QuestionDotToken != nil {
		return l.fail(node, "string.optional_call", "optional string method calls require managed callable properties"), true
	}
	receiver := property.Expression
	kinds := scalarKinds(l.check.GetTypeAtLocation(receiver))
	if kinds&scalarString == 0 || kinds&^(scalarString|scalarNull|scalarUndefined) != 0 {
		return "", false
	}
	if !l.standardArraySignature(node) {
		return "", false
	}
	if l.nativeText {
		return l.nativeStringBuiltin(node, name, receiver)
	}
	return l.managedStringBuiltin(node, keepTag, name, receiver)
}

func (l *lowerer) preludeByteCharCodeAt(node *ast.Node, name string) (string, bool) {
	if name != "charCodeAt" {
		return "", false
	}
	call := node.AsCallExpression()
	arguments := call.Arguments.Nodes
	if len(arguments) != 1 {
		return l.fail(node, "string.char_code_at_arity", "charCodeAt requires one index argument"), true
	}
	property := call.Expression.AsPropertyAccessExpression()
	index := l.expression(arguments[0])
	if scalarKinds(l.check.GetTypeAtLocation(arguments[0])) == scalarNumber {
		index = "cast(s64)(" + index + ")"
	}
	return "cast(float64)(" + l.expression(property.Expression) + "[" + index + "])", true
}

func (l *lowerer) nativeStringArguments(node *ast.Node) []*ast.Node {
	arguments := node.AsCallExpression().Arguments.Nodes
	for _, argument := range arguments {
		if argument.Kind == ast.KindSpreadElement {
			return nil
		}
	}
	if arguments == nil {
		return []*ast.Node{}
	}
	return arguments
}

func (l *lowerer) nativeStringArity(node *ast.Node, least, most int) bool {
	arguments := l.nativeStringArguments(node)
	if arguments == nil || len(arguments) < least || len(arguments) > most {
		return false
	}
	return true
}

func (l *lowerer) nativeStringSearch(node *ast.Node, name string, argument *ast.Node) (string, bool) {
	if scalarKinds(l.check.GetTypeAtLocation(argument)) != scalarString {
		return l.fail(node, "string.regexp_pattern", name+" requires a string search pattern; RegExp patterns are unsupported"), true
	}
	return l.expression(argument), true
}

func (l *lowerer) nativeStringIndex(node *ast.Node, arguments []*ast.Node, index int, fallback string) string {
	if index < len(arguments) {
		return l.expression(arguments[index])
	}
	return fallback
}

func (l *lowerer) nativeStringBuiltin(node *ast.Node, name string, receiver *ast.Node) (string, bool) {
	qualifier := l.preludeImport("ts_prelude_string", l.span(node))
	switch name {
	case "repeat", "padStart", "padEnd":
		return "", false
	case "trim", "trimStart", "trimEnd", "toUpperCase", "toLowerCase":
		if !l.nativeStringArity(node, 0, 0) {
			return l.fail(node, "string.method_arity", name+" requires an empty argument list"), true
		}
		return qualifier + ".String" + stringMethodName(name) + "(" + l.expression(receiver) + ")", true
	case "charAt", "charCodeAt":
		if !l.nativeStringArity(node, 0, 1) {
			return l.fail(node, "string.method_arity", name+" requires one optional index argument"), true
		}
		arguments := l.nativeStringArguments(node)
		index := l.nativeStringIndex(node, arguments, 0, "0.0")
		return qualifier + ".String" + stringMethodName(name) + "(" + l.expression(receiver) + ", " + index + ")", true
	case "at":
		if !l.nativeStringArity(node, 1, 1) {
			return l.fail(node, "string.method_arity", "at requires one index argument"), true
		}
		arguments := l.nativeStringArguments(node)
		return l.nativeStringOption(node, receiver, arguments[0], "StringAtBounds", "StringUnit", "string")
	case "codePointAt":
		if !l.nativeStringArity(node, 0, 1) {
			return l.fail(node, "string.method_arity", "codePointAt requires one optional index argument"), true
		}
		arguments := l.nativeStringArguments(node)
		index := l.nativeStringIndex(node, arguments, 0, "0.0")
		test := qualifier + ".StringCodePointBounds(" + l.expression(receiver) + ", " + index + ")"
		value := qualifier + ".StringCodePointAt(" + l.expression(receiver) + ", " + index + ")"
		option := l.optionType("float64")
		return "(ifx " + test + " then " + option + ".{has_value = true, value = " + value + "} else " + option + ".{})", true
	case "indexOf", "includes", "startsWith":
		if !l.nativeStringArity(node, 1, 2) {
			return l.fail(node, "string.method_arity", name+" requires a search string and an optional position"), true
		}
		arguments := l.nativeStringArguments(node)
		search, ok := l.nativeStringSearch(node, name, arguments[0])
		if !ok {
			return search, true
		}
		position := l.nativeStringIndex(node, arguments, 1, "0.0")
		return qualifier + ".String" + stringMethodName(name) + "(" + l.expression(receiver) + ", " + search + ", " + position + ")", true
	case "lastIndexOf", "endsWith":
		if !l.nativeStringArity(node, 1, 2) {
			return l.fail(node, "string.method_arity", name+" requires a search string and an optional limit"), true
		}
		arguments := l.nativeStringArguments(node)
		search, ok := l.nativeStringSearch(node, name, arguments[0])
		if !ok {
			return search, true
		}
		limit := l.nativeStringIndex(node, arguments, 1, "0.0")
		present := "false"
		if len(arguments) == 2 {
			present = "true"
		}
		return qualifier + ".String" + stringMethodName(name) + "(" + l.expression(receiver) + ", " + search + ", " + limit + ", " + present + ")", true
	case "slice", "substring":
		if !l.nativeStringArity(node, 0, 2) {
			return l.fail(node, "string.method_arity", name+" accepts optional start and end indices"), true
		}
		arguments := l.nativeStringArguments(node)
		start := l.nativeStringIndex(node, arguments, 0, "0.0")
		end := l.nativeStringIndex(node, arguments, 1, "0.0")
		hasEnd := "false"
		if len(arguments) == 2 {
			hasEnd = "true"
		}
		return qualifier + ".String" + stringMethodName(name) + "(" + l.expression(receiver) + ", " + start + ", " + end + ", " + hasEnd + ")", true
	case "replace":
		if !l.nativeStringArity(node, 2, 2) {
			return l.fail(node, "string.method_arity", "replace requires a search string and a replacement"), true
		}
		arguments := l.nativeStringArguments(node)
		search, ok := l.nativeStringSearch(node, name, arguments[0])
		if !ok {
			return search, true
		}
		if scalarKinds(l.check.GetTypeAtLocation(arguments[1])) != scalarString {
			return l.fail(node, "string.replace_replacement", "replace requires a string replacement"), true
		}
		return qualifier + ".StringReplace(" + l.expression(receiver) + ", " + search + ", " + l.expression(arguments[1]) + ")", true
	case "concat":
		arguments := l.nativeStringArguments(node)
		if arguments == nil {
			return l.fail(node, "string.concat_spread", "concat argument spreads require an iterator"), true
		}
		joined := l.expression(receiver)
		for _, argument := range arguments {
			if scalarKinds(l.check.GetTypeAtLocation(argument)) != scalarString {
				return l.fail(argument, "string.concat_argument", "concat requires string arguments"), true
			}
			joined = qualifier + ".StringConcat2(" + joined + ", " + l.expression(argument) + ")"
		}
		return joined, true
	}
	return "", false
}

func (l *lowerer) nativeStringOption(node *ast.Node, receiver, index *ast.Node, bounds, value, kind string) (string, bool) {
	span := l.span(node)
	qualifier := l.preludeImport("ts_prelude_string", span)
	test := qualifier + "." + bounds + "(" + l.expression(receiver) + ", " + l.expression(index) + ")"
	unit := qualifier + "." + value + "(" + l.expression(receiver) + ", " + l.expression(index) + ")"
	option := l.optionType(kind)
	return "(ifx " + test + " then " + option + ".{has_value = true, value = " + unit + "} else " + option + ".{})", true
}

func stringMethodName(name string) string {
	switch name {
	case "charAt":
		return "CharAt"
	case "charCodeAt":
		return "CharCodeAt"
	case "codePointAt":
		return "CodePointAt"
	case "indexOf":
		return "IndexOf"
	case "lastIndexOf":
		return "LastIndexOf"
	case "includes":
		return "Includes"
	case "startsWith":
		return "StartsWith"
	case "endsWith":
		return "EndsWith"
	case "slice":
		return "Slice"
	case "substring":
		return "Substring"
	case "trim":
		return "Trim"
	case "trimStart":
		return "TrimStart"
	case "trimEnd":
		return "TrimEnd"
	case "toUpperCase":
		return "ToUpper"
	case "toLowerCase":
		return "ToLower"
	case "replace":
		return "Replace"
	case "concat":
		return "Concat"
	}
	return ""
}

func (l *lowerer) managedStringArgument(node *ast.Node, argument *ast.Node, numeric bool) string {
	if numeric {
		return l.arrayStage(argument, l.scalarOperation("NumberProjection")+"("+l.scalarValue(argument)+")")
	}
	return l.arrayStage(argument, l.scalarValue(argument))
}

func (l *lowerer) managedStringBuiltin(node *ast.Node, keepTag bool, name string, receiver *ast.Node) (string, bool) {
	span := l.span(node)
	receiverValue := l.arrayReceiver(receiver)
	arguments := node.AsCallExpression().Arguments.Nodes
	for _, argument := range arguments {
		if argument.Kind == ast.KindSpreadElement {
			return l.fail(argument, "string.method_spread", "string method argument spreads require an iterator"), true
		}
	}
	stringArgument := func(index int) (string, bool) {
		if index >= len(arguments) || scalarKinds(l.check.GetTypeAtLocation(arguments[index])) != scalarString {
			return l.fail(node, "string.regexp_pattern", name+" requires a string search pattern; RegExp patterns are unsupported"), true
		}
		return l.managedStringArgument(node, arguments[index], false), false
	}
	numberArgument := func(index int, fallback string) string {
		if index < len(arguments) {
			return l.managedStringArgument(node, arguments[index], true)
		}
		return fallback
	}
	var result string
	switch name {
	case "trim", "trimStart", "trimEnd", "toUpperCase", "toLowerCase":
		if len(arguments) != 0 {
			return l.fail(node, "string.method_arity", name+" requires an empty argument list"), true
		}
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ")"
	case "charAt", "charCodeAt", "codePointAt", "at":
		if len(arguments) > 1 {
			return l.fail(node, "string.method_arity", name+" requires one optional index argument"), true
		}
		index := numberArgument(0, "0.0")
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ", " + index + ")"
	case "indexOf", "includes", "startsWith":
		if len(arguments) < 1 || len(arguments) > 2 {
			return l.fail(node, "string.method_arity", name+" requires a search string and an optional position"), true
		}
		search, fail := stringArgument(0)
		if fail {
			return search, true
		}
		position := numberArgument(1, "0.0")
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ", " + search + ", " + position + ")"
	case "lastIndexOf", "endsWith":
		if len(arguments) < 1 || len(arguments) > 2 {
			return l.fail(node, "string.method_arity", name+" requires a search string and an optional limit"), true
		}
		search, fail := stringArgument(0)
		if fail {
			return search, true
		}
		limit := numberArgument(1, "0.0")
		present := "false"
		if len(arguments) == 2 {
			present = "true"
		}
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ", " + search + ", " + limit + ", " + present + ")"
	case "slice", "substring":
		if len(arguments) > 2 {
			return l.fail(node, "string.method_arity", name+" accepts optional start and end indices"), true
		}
		start := numberArgument(0, "0.0")
		end := numberArgument(1, "0.0")
		hasEnd := "false"
		if len(arguments) == 2 {
			hasEnd = "true"
		}
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ", " + start + ", " + end + ", " + hasEnd + ")"
	case "repeat":
		if len(arguments) != 1 {
			return l.fail(node, "string.method_arity", "repeat requires one count argument"), true
		}
		count := numberArgument(0, "0.0")
		units := l.arrayStage(node, l.closuresOperation("StringUnits")+"("+receiverValue+")")
		l.stringThrowRangeError(node, count+" < 0.0", "Invalid count value")
		l.stringThrowRangeError(node, count+" * "+units+" > 9007199254740991.0", "Invalid string length")
		result = l.closuresOperation("StringRepeat") + "(__ts_execution, " + receiverValue + ", " + count + ")"
	case "padStart", "padEnd":
		if len(arguments) < 1 || len(arguments) > 2 {
			return l.fail(node, "string.method_arity", name+" requires a target length and an optional fill string"), true
		}
		maxLength := numberArgument(0, "0.0")
		units := l.arrayStage(node, l.closuresOperation("StringUnits")+"("+receiverValue+")")
		l.stringThrowRangeError(node, maxLength+" + "+units+" > 9007199254740991.0", "Invalid string length")
		fill := l.arrayStage(node, l.scalarOperation("String")+"("+l.internString(" ", span)+")")
		hasFill := "false"
		if len(arguments) == 2 {
			if scalarKinds(l.check.GetTypeAtLocation(arguments[1])) != scalarString {
				return l.fail(node, "string.pad_fill", name+" requires a string fill"), true
			}
			fill = l.managedStringArgument(node, arguments[1], false)
			hasFill = "true"
		}
		result = l.closuresOperation("String"+stringMethodName(name)) + "(__ts_execution, " + receiverValue + ", " + maxLength + ", " + fill + ", " + hasFill + ")"
	case "replace":
		if len(arguments) != 2 {
			return l.fail(node, "string.method_arity", "replace requires a search string and a replacement"), true
		}
		search, fail := stringArgument(0)
		if fail {
			return search, true
		}
		if scalarKinds(l.check.GetTypeAtLocation(arguments[1])) != scalarString {
			return l.fail(node, "string.replace_replacement", "replace requires a string replacement"), true
		}
		replacement := l.managedStringArgument(node, arguments[1], false)
		result = l.closuresOperation("StringReplace") + "(__ts_execution, " + receiverValue + ", " + search + ", " + replacement + ")"
	case "concat":
		joined := receiverValue
		for _, argument := range arguments {
			if scalarKinds(l.check.GetTypeAtLocation(argument)) != scalarString {
				return l.fail(argument, "string.concat_argument", "concat requires string arguments"), true
			}
			value := l.managedStringArgument(node, argument, false)
			joined = l.arrayStage(node, l.closuresOperation("StringConcat")+"(__ts_execution, "+joined+", "+value+")")
		}
		result = joined
	default:
		return "", false
	}
	result = l.arrayStage(node, result)
	if name == "at" || name == "codePointAt" {
		return result, true
	}
	if keepTag {
		return result, true
	}
	return l.scalarProjection(node, result), true
}

func (l *lowerer) stringThrowRangeError(node *ast.Node, condition, message string) {
	l.closurePending = append(l.closurePending,
		emittedLine{l.span(node), "if " + condition + " {"},
		emittedLine{l.span(node), "__ts_classes.ThrowError(__ts_execution, __ts_class_realm.intrinsics.rangeErrorPrototype, " + l.site(node) + ", " + quoteZiran(message) + ", " + l.closureCompletionPtr() + ")"},
		emittedLine{l.span(node), l.closureGuardText(node)},
		emittedLine{l.span(node), "}"})
}
