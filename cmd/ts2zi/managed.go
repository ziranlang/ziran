package main

import (
	"context"
	"fmt"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
	"github.com/microsoft/TypeScript/tsc/internal/checker"
	"github.com/microsoft/TypeScript/tsc/internal/compiler"
	"github.com/microsoft/TypeScript/tsc/internal/tspath"
)

type managedProject struct {
	entryFile tspath.RootedFilePath
	entryName string
}

type managedFrame struct {
	slots    int
	bindings map[*ast.Symbol]int
}

type managedAccess struct {
	node     *ast.Node
	receiver *ast.Node
	key      *ast.Node
	computed bool
	optional bool
}

func recordStorage(check *checker.Checker, typ *checker.Type) bool {
	if typ == nil || typ.Flags()&checker.TypeFlagsObject == 0 ||
		typ.IsClass() || typ.IsTupleType() || check.IsArrayType(typ) ||
		len(check.GetSignaturesOfType(typ, checker.SignatureKindCall)) != 0 ||
		len(check.GetSignaturesOfType(typ, checker.SignatureKindConstruct)) != 0 {
		return false
	}
	for _, field := range check.GetPropertiesOfType(typ) {
		for _, declaration := range field.Declarations() {
			switch declaration.Kind {
			case ast.KindPropertySignature, ast.KindPropertyAssignment, ast.KindShorthandPropertyAssignment:
				if ast.GetSourceFileOfNode(declaration).IsDeclarationFile {
					return false
				}
			default:
				return false
			}
		}
	}
	return true
}

func recordValueType(check *checker.Checker, typ *checker.Type) bool {
	if typ == nil {
		return false
	}
	if typ.Flags()&checker.TypeFlagsUnion == 0 {
		return recordStorage(check, typ)
	}
	found := false
	for _, member := range typ.Types() {
		if recordStorage(check, member) {
			found = true
		} else if scalarKinds(member) == 0 {
			return false
		}
	}
	return found
}

func discoverManaged(ctx context.Context, program *compiler.Program, files []*ast.SourceFile, paths map[tspath.RootedFilePath]string, entries []string) *managedProject {
	var info *managedProject
	for _, file := range files {
		check, done := program.GetTypeCheckerForFile(ctx, file)
		var scan func(*ast.Node) bool
		scan = func(node *ast.Node) bool {
			switch node.Kind {
			case ast.KindUnionType, ast.KindVariableDeclaration, ast.KindParameter, ast.KindObjectLiteralExpression:
				if recordValueType(check, check.GetTypeAtLocation(node)) {
					return true
				}
			}
			return node.ForEachChild(scan)
		}
		found := scan(file.AsNode())
		done()
		if found {
			info = &managedProject{}
			break
		}
	}
	if info == nil {
		return nil
	}
	for _, entry := range entries {
		module, name, ok := strings.Cut(entry, ":")
		if !ok {
			continue
		}
		var nested tspath.RootedFilePath
		for _, file := range files {
			path := strings.TrimSuffix(paths[file.FileName()], ".zi")
			if path != module && !strings.HasSuffix(path, "/"+module) {
				continue
			}
			for _, declaration := range file.Statements.Nodes {
				if declaration.Kind == ast.KindFunctionDeclaration && declaration.Body() != nil &&
					declaration.Name() != nil && declaration.Name().Text() == name {
					if path == module {
						info.entryFile, info.entryName = file.FileName(), name
						return info
					}
					if nested == "" {
						nested = file.FileName()
					}
					break
				}
			}
		}
		if nested != "" {
			info.entryFile, info.entryName = nested, name
			return info
		}
	}
	return info
}

func (l *lowerer) managedValueType(typ *checker.Type) bool {
	return l.managed != nil && recordValueType(l.check, typ)
}

func (l *lowerer) valueTagged(typ *checker.Type) bool {
	return !l.nativeText && (taggedScalar(typ) || l.managedValueType(typ) || l.functionValueType(typ) || l.classValueType(typ) || l.promiseValueType(typ) || l.closureArrayElements(typ) != nil)
}

func (l *lowerer) managedEntry(decl *ast.Node) bool {
	return l.managed != nil && l.managed.entryFile == ast.GetSourceFileOfNode(decl).FileName() &&
		decl.Name() != nil && l.managed.entryName == decl.Name().Text()
}

func (l *lowerer) emitManagedEntry(decl *ast.Node, name string) {
	typ := l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(decl))
	kinds := scalarKinds(typ)
	isVoid := typ.Flags()&checker.TypeFlagsVoid != 0
	if len(decl.Parameters()) != 0 || (!isVoid && kinds != scalarBoolean) {
		l.fail(decl, "managed.entry_signature", "managed program entry requires no parameters and a void or boolean result")
		return
	}
	result := ""
	if !isVoid {
		result = " -> " + l.resolvedType(decl, typ)
	}
	l.line(decl, "#scope_export")
	l.line(decl, name+" :: ()"+result+" {")
	l.line(decl, "__ts_session: __ts_objects.Session")
	l.line(decl, "__ts_objects.BeginSession(*__ts_session)")
	l.line(decl, "defer __ts_objects.EndSession(*__ts_session)")
	l.guardModuleEntry(decl, "*__ts_session.context")
	invoke := "__ts_body_" + name + "(*__ts_session.context)"
	if !isVoid {
		invoke = "return " + invoke
	}
	l.line(decl, invoke)
	l.line(decl, "}")
}

func (l *lowerer) rootValue(node *ast.Node, slot int, value string) string {
	if l.frame == nil {
		return l.fail(node, "managed.module_initialization", "managed values require an initialized execution context")
	}
	return fmt.Sprintf("__ts_objects.RootValue(__ts_execution, __ts_frame, %d, %s)", slot, value)
}

func (l *lowerer) rootTemporary(node *ast.Node, value string) string {
	if l.frame == nil {
		return l.fail(node, "managed.module_initialization", "managed values require an initialized execution context")
	}
	slot := l.frame.slots
	l.frame.slots++
	return l.rootValue(node, slot, value)
}

func (l *lowerer) rootBinding(node *ast.Node, symbol *ast.Symbol, value string) string {
	if l.frame == nil {
		return l.fail(node, "managed.module_initialization", "managed bindings require an initialized execution context")
	}
	slot, exists := l.frame.bindings[symbol]
	if !exists {
		slot = l.frame.slots
		l.frame.slots++
		l.frame.bindings[symbol] = slot
	}
	return l.rootValue(node, slot, value)
}

func (l *lowerer) managedCall(node, callee *ast.Node, declaration *ast.Node, arguments []string) string {
	if l.frame == nil {
		return l.fail(node, "managed.module_initialization", "managed calls require an initialized execution context")
	}
	target := l.expression(callee)
	if l.managedEntry(declaration) {
		dot := strings.LastIndexByte(target, '.') + 1
		target = target[:dot] + "__ts_body_" + target[dot:]
	}
	invoke, throwing := l.throwingCall(node, target, append([]string{"__ts_execution"}, arguments...))
	if !throwing {
		invoke = target + "(" + strings.Join(append([]string{"__ts_execution"}, arguments...), ", ") + ")"
	}
	result := l.check.GetReturnTypeOfSignature(l.check.GetSignatureFromDeclaration(declaration))
	if l.managedValueType(result) {
		return l.rootTemporary(node, invoke)
	}
	return invoke
}

func (l *lowerer) recordKey(node *ast.Node) string {
	switch node.Kind {
	case ast.KindIdentifier, ast.KindStringLiteral, ast.KindNoSubstitutionTemplateLiteral:
		return l.internString(node.Text(), l.span(node))
	default:
		return l.unsupported(node, "managed_property_key")
	}
}

func (l *lowerer) managedRecord(node *ast.Node) string {
	name := "__ts_object"
	allocated := l.rootTemporary(node, "__ts_objects.NewRecord(__ts_execution)")
	span := l.span(node)
	lines := []emittedLine{{span, name + " := " + allocated}}
	for _, property := range node.AsObjectLiteralExpression().Properties.Nodes {
		if property.Kind != ast.KindPropertyAssignment || property.Name().Text() == "__proto__" {
			return l.unsupported(property, "managed_object_member")
		}
		key := l.recordKey(property.Name())
		value := l.scalarValue(property.Initializer())
		lines = append(lines, emittedLine{l.span(property), "__ts_objects.SetRecordField(__ts_execution, " + name + ", " + key + ", " + value + ")"})
	}
	lines = append(lines, emittedLine{span, "return " + name})
	return l.scopedValue(lines)
}

func (l *lowerer) managedMember(node *ast.Node) managedAccess {
	var member managedAccess
	switch node.Kind {
	case ast.KindPropertyAccessExpression:
		property := node.AsPropertyAccessExpression()
		member = managedAccess{node: node, receiver: property.Expression, key: property.Name(), optional: property.QuestionDotToken != nil}
	case ast.KindElementAccessExpression:
		element := node.AsElementAccessExpression()
		member = managedAccess{node: node, receiver: element.Expression, key: element.ArgumentExpression, computed: true, optional: element.QuestionDotToken != nil}
	default:
		return managedAccess{}
	}
	if !l.managedValueType(l.check.GetTypeAtLocation(member.receiver)) {
		return managedAccess{}
	}
	return member
}

func (l *lowerer) managedProperty(node *ast.Node, member managedAccess, keepTag bool) string {
	value := l.managedPropertyChain(member, nil)
	if keepTag {
		return value
	}
	return l.scalarProjection(node, value)
}

func (l *lowerer) managedPropertyChain(member managedAccess, tail func(string) string) string {
	node := member.node
	steps := []managedAccess{member}
	if node.Flags&ast.NodeFlagsOptionalChain != 0 {
		for member.receiver.Flags&ast.NodeFlagsOptionalChain != 0 {
			base := member.receiver
			if l.isSelectedOptionalCall(base) {
				return l.selectedCallResult(base, base.Expression(), func(receiver string) string {
					return l.managedPropertySteps(steps, receiver, tail)
				})
			}
			if l.knownOptionalCall(base) {
				break
			}
			previous := l.managedMember(base)
			if previous.node == nil {
				return l.unsupported(node, "optional_chain_completion")
			}
			steps = append(steps, previous)
			member = previous
		}
	}
	return l.managedPropertySteps(steps, l.scalarValue(member.receiver), tail)
}

func (l *lowerer) managedPropertySteps(steps []managedAccess, base string, tail func(string) string) string {
	member := steps[len(steps)-1]
	steps = steps[:len(steps)-1]
	receiver := base
	if member.optional {
		receiver = "__ts_receiver"
	}
	value := l.managedPropertyValue(member, receiver)
	if len(steps) != 0 {
		value = l.managedPropertySteps(steps, value, tail)
	} else if tail != nil {
		value = tail(value)
	}
	if member.optional {
		return l.optionalContinuation(member.node, base, value)
	}
	return value
}

func (l *lowerer) managedPropertyValue(member managedAccess, receiver string) string {
	var value string
	const get = "__ts_objects.GetOwnOrInherited"
	span := l.span(member.node)
	if member.computed {
		key := l.managedStringKey(member.key)
		value = l.scopedValue([]emittedLine{
			{span, "__ts_member_base := " + receiver},
			{l.span(member.key), "__ts_member_key := " + key},
			{span, "return " + get + "(__ts_member_base, __ts_member_key).value"},
		})
	} else {
		if objectPrototypeKey(member.key.Text()) && !authoredRecordField(l.check.GetSymbolAtLocation(member.key)) {
			return l.unsupported(member.node, "managed_prototype_member")
		}
		value = get + "(" + receiver + ", " + l.recordKey(member.key) + ").value"
	}
	if l.managedValueType(l.check.GetTypeAtLocation(member.node)) {
		return l.rootTemporary(member.node, value)
	}
	return value
}

func (l *lowerer) managedStringKey(node *ast.Node) string {
	if !dataKeyType(l.check.GetTypeAtLocation(node)) {
		return l.unsupported(node, "managed_computed_property_key")
	}
	return l.expression(node)
}

func dataKeyType(typ *checker.Type) bool {
	if typ == nil {
		return false
	}
	if typ.Flags()&checker.TypeFlagsUnion != 0 {
		for _, member := range typ.Types() {
			if !dataKeyType(member) {
				return false
			}
		}
		return true
	}
	return typ.Flags()&checker.TypeFlagsStringLiteral != 0 &&
		!objectPrototypeKey(typ.AsLiteralType().Value().(string))
}

func (l *lowerer) instanceOf(node, value, constructor *ast.Node) string {
	if l.nativeCompletions && l.standardValue(constructor, "RangeError") {
		return "__ts_objects.HasPrototype(" + l.scalarValue(value) + ", __ts_classes.ModuleClassRealm().intrinsics.rangeErrorPrototype)"
	}
	if l.classValueType(l.check.GetTypeAtLocation(constructor)) {
		return l.classInstanceOf(node, value, constructor)
	}
	if l.moduleLexicalCells && l.standardValue(constructor, "ReferenceError") {
		return "__ts_objects.HasPrototype(" + l.scalarValue(value) + ", __ts_class_realm.intrinsics.referenceErrorPrototype)"
	}
	if l.numericArrays {
		if l.standardValue(constructor, "RangeError") {
			return "__ts_objects.HasPrototype(" + l.scalarValue(value) + ", __ts_class_realm.intrinsics.rangeErrorPrototype)"
		}
		if l.standardValue(constructor, "TypeError") {
			return "__ts_objects.HasPrototype(" + l.scalarValue(value) + ", __ts_class_realm.intrinsics.typeErrorPrototype)"
		}
		if l.standardValue(constructor, "Array") {
			return l.closuresOperation("ArrayInstanceOf") + "(__ts_execution, " + l.scalarValue(value) + ")"
		}
		if l.closureArrayElements(l.check.GetTypeAtLocation(value)) != nil && l.standardValue(constructor, "Object") {
			return "__ts_objects.IsObjectInstance(__ts_execution, " + l.scalarValue(value) + ")"
		}
	}
	target := unwrapParens(constructor)
	if l.managed == nil || !l.managedValueType(l.check.GetTypeAtLocation(value)) || target.Kind != ast.KindIdentifier || target.Text() != "Object" {
		return l.unsupported(node, "instanceof_constructor")
	}
	symbol := l.check.GetSymbolAtLocation(target)
	if symbol == nil || len(symbol.Declarations()) == 0 {
		return l.unsupported(node, "instanceof_constructor")
	}
	for _, declaration := range symbol.Declarations() {
		if !l.program.IsSourceFileDefaultLibrary(ast.GetSourceFileOfNode(declaration).PathKey()) {
			return l.unsupported(node, "instanceof_constructor")
		}
	}
	return "__ts_objects.IsObjectInstance(__ts_execution, " + l.scalarValue(value) + ")"
}

func objectPrototypeKey(key string) bool {
	switch key {
	case "constructor", "__defineGetter__", "__defineSetter__", "hasOwnProperty", "__lookupGetter__", "__lookupSetter__",
		"isPrototypeOf", "propertyIsEnumerable", "toString", "valueOf", "__proto__", "toLocaleString":
		return true
	}
	return false
}
