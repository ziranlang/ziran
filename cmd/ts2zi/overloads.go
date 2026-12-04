package main

import (
	"fmt"
	"os"
	"path/filepath"
	"strconv"
	"strings"

	"github.com/microsoft/TypeScript/tsc/internal/ast"
)

type scalarOverload struct {
	procedure *ast.Node
	name      string
	scope     string
	result    string
}

type overloadOpen struct {
	form  string
	scope string
}

type overloadPackageRoot struct {
	path  string
	owner string
}

func (l *lowerer) collectOverloadOpens() {
	for index, statement := range l.file.Statements.Nodes {
		if statement.Kind != ast.KindVariableStatement {
			continue
		}
		list := statement.AsVariableStatement().DeclarationList
		for _, decl := range list.AsVariableDeclarationList().Declarations.Nodes {
			if !l.contractType(decl.Type(), "OpenOverloads") {
				continue
			}
			args := decl.Type().TypeArguments()
			if list.Flags&ast.NodeFlagsConst == 0 || statement.ModifierFlags()&ast.ModifierFlagsAmbient == 0 ||
				statement.ModifierFlags()&ast.ModifierFlagsExport != 0 || (len(args) != 3 && len(args) != 4) ||
				args[0].Kind != ast.KindTypeQuery || args[1].Kind != ast.KindLiteralType || args[2].Kind != ast.KindLiteralType {
				l.fail(decl, "contract.overload_open", "OpenOverloads requires a local ambient constant with a namespace, import form and scope")
				return
			}
			name := args[0].AsTypeQueryNode().ExprName
			form, scope := args[1].AsLiteralTypeNode().Literal, args[2].AsLiteralTypeNode().Literal
			imported := l.scalarOverloadImport(name)
			if imported == nil || name.Kind != ast.KindIdentifier || imported.Parent != l.file.AsNode() {
				l.fail(decl, "contract.overload_open", "OpenOverloads requires a direct module namespace import")
				return
			}
			clause := imported.AsImportDeclaration().ImportClause.AsImportClause()
			bindings := clause.NamedBindings
			if clause.IsTypeOnly() || bindings == nil || bindings.Kind != ast.KindNamespaceImport ||
				l.check.GetSymbolAtLocation(name) != l.check.GetSymbolAtLocation(bindings.Name()) {
				l.fail(decl, "contract.overload_open", "OpenOverloads requires a direct module namespace import")
				return
			}
			if form.Kind != ast.KindStringLiteral || (form.Text() != "open" && form.Text() != "using") ||
				scope.Kind != ast.KindStringLiteral || (scope.Text() != "file" && scope.Text() != "module" && scope.Text() != "package" && scope.Text() != "export") {
				l.fail(decl, "contract.overload_open", "OpenOverloads requires a valid import form and scope")
				return
			}
			if _, duplicate := l.overloadOpens[imported]; duplicate {
				l.fail(decl, "contract.overload_open", "a namespace can have only one OpenOverloads descriptor")
				return
			}
			if l.overloadOpens == nil {
				l.overloadOpens = make(map[*ast.Node]overloadOpen)
			}
			l.overloadOpens[imported] = overloadOpen{form.Text(), scope.Text()}
			if len(args) == 4 {
				nodes := l.file.Statements.Nodes
				if form.Text() != "open" || args[3].Kind != ast.KindLiteralType || args[3].AsLiteralTypeNode().Literal.Kind != ast.KindTrueKeyword ||
					decl.Name() == nil || decl.Name().Kind != ast.KindIdentifier || decl.Name().Text() != name.Text()+"OpenOverloads" ||
					index+1 >= len(nodes) || nodes[index+1].Kind != ast.KindImportDeclaration {
					l.fail(decl, "contract.overload_open", "an open import view requires the matching named import immediately after its descriptor")
					return
				}
				view := nodes[index+1]
				viewDecl := view.AsImportDeclaration()
				if viewDecl.ModuleSpecifier.Text() != imported.AsImportDeclaration().ModuleSpecifier.Text() ||
					viewDecl.ImportClause == nil || viewDecl.ImportClause.AsImportClause().NamedBindings == nil ||
					viewDecl.ImportClause.AsImportClause().NamedBindings.Kind != ast.KindNamedImports {
					l.fail(view, "contract.overload_open", "an open import view must name bindings from its namespace's module")
					return
				}
				if l.overloadOpenViews == nil {
					l.overloadOpenViews = make(map[*ast.Node]*ast.Node)
				}
				l.overloadOpenViews[view] = imported
			}
		}
	}
}

type overloadFile struct {
	number   int
	scope    string
	position int
}

type overloadLoad struct {
	parent   int
	position int
	request  string
	site     *ast.Node
}

// overloadFileKey identifies declarations with no direct procedure type query.
// A wide enum uses its const object as the emitted declaration.
func (l *lowerer) overloadFileKey(node *ast.Node) (kind string, identifier *ast.Node) {
	switch node.Kind {
	case ast.KindImportDeclaration:
		clause := node.AsImportDeclaration().ImportClause
		if clause != nil && clause.AsImportClause().NamedBindings != nil {
			bindings := clause.AsImportClause().NamedBindings
			if bindings.Kind == ast.KindNamespaceImport {
				kind, identifier = "import", bindings.Name()
			}
		}
	case ast.KindInterfaceDeclaration, ast.KindEnumDeclaration, ast.KindTypeAliasDeclaration:
		kind, identifier = "type", node.Name()
		if node.Kind == ast.KindTypeAliasDeclaration && l.checkedWideEnumerationAlias(node) {
			return "", nil
		}
	case ast.KindFunctionDeclaration:
		kind, identifier = "procedure", node.Name()
	case ast.KindVariableStatement:
		list := node.AsVariableStatement().DeclarationList
		decls := list.AsVariableDeclarationList().Declarations.Nodes
		if len(decls) != 1 {
			return "", nil
		}
		decl := decls[0]
		if node.ModifierFlags()&ast.ModifierFlagsAmbient != 0 {
			return "", nil
		}
		kind, identifier = "global", decl.Name()
		if list.Flags&ast.NodeFlagsConst != 0 {
			kind = "constant"
			if wideEnumerationMembers(decl) != nil && l.wideEnumerationAlias(identifier.Text()) != nil {
				kind = "type"
			}
		}
	}
	if identifier == nil || identifier.Kind != ast.KindIdentifier {
		return "", nil
	}
	return kind, identifier
}

func (l *lowerer) collectOverloadFiles() {
	keys := make(map[string][]*ast.Node)
	for _, node := range l.file.Statements.Nodes {
		if kind, name := l.overloadFileKey(node); name != nil {
			key := kind + ":" + name.Text()
			keys[key] = append(keys[key], node)
		}
	}
	for _, statement := range l.file.Statements.Nodes {
		if statement.Kind != ast.KindVariableStatement {
			continue
		}
		list := statement.AsVariableStatement().DeclarationList
		declarations := list.AsVariableDeclarationList().Declarations.Nodes
		for _, decl := range declarations {
			if l.contractType(decl.Type(), "OverloadLoad") {
				l.readOverloadLoad(statement, list, decl)
				continue
			}
			if !l.contractType(decl.Type(), "OverloadFile") {
				continue
			}
			args := decl.Type().TypeArguments()
			if !l.nativeText || len(declarations) != 1 || list.Flags&ast.NodeFlagsConst == 0 ||
				statement.ModifierFlags()&ast.ModifierFlagsAmbient == 0 || statement.ModifierFlags()&ast.ModifierFlagsExport != 0 ||
				(len(args) != 4 && len(args) != 5) || args[1].Kind != ast.KindLiteralType || args[2].Kind != ast.KindLiteralType {
				l.fail(decl, "contract.overload_file", "OverloadFile requires a local ambient constant with a declaration, file number and scope")
				return
			}
			var target *ast.Node
			keyed := args[0].Kind == ast.KindLiteralType
			if keyed {
				key := args[0].AsLiteralTypeNode().Literal
				kind, name, ok := strings.Cut(key.Text(), ":")
				if !ok || key.Kind != ast.KindStringLiteral || len(keys[key.Text()]) != 1 ||
					decl.Name().Kind != ast.KindIdentifier || decl.Name().Text() != "__zi_overload_file_"+kind+"_"+name {
					l.fail(decl, "contract.overload_file", "OverloadFile requires a unique directly declared local binding with the named kind")
					return
				}
				target = keys[key.Text()][0]
			} else if args[0].Kind == ast.KindTypeQuery {
				query := args[0].AsTypeQueryNode().ExprName
				target = l.declarationForName(query)
				if query.Kind != ast.KindIdentifier || target == nil || target.Kind != ast.KindFunctionDeclaration ||
					target.Parent != l.file.AsNode() || target.Body() == nil || decl.Name().Kind != ast.KindIdentifier || decl.Name().Text() != query.Text()+"OverloadFile" {
					l.fail(decl, "contract.overload_file", "OverloadFile requires its directly declared local procedure")
					return
				}
			} else {
				l.fail(decl, "contract.overload_file", "OverloadFile requires a declaration key or a direct procedure type query")
				return
			}
			position := overloadFileNumber(args[3])
			if position <= 0 {
				l.fail(args[3], "contract.overload_file", "OverloadFile requires a positive authored position")
				return
			}
			scope := args[2].AsLiteralTypeNode().Literal
			number := overloadFileNumber(args[1])
			if scope.Kind != ast.KindStringLiteral || number < 0 {
				l.fail(decl, "contract.overload_file", "OverloadFile requires a nonnegative integer file number and a literal scope")
				return
			}
			switch scope.Text() {
			case "file", "module", "package", "export":
			default:
				l.fail(scope, "contract.overload_file", "the file declaration scope must be file, module, package or export")
				return
			}
			exported := scope.Text() == "package" || scope.Text() == "export"
			if target.Kind != ast.KindImportDeclaration && exported != (target.ModifierFlags()&ast.ModifierFlagsExport != 0) {
				l.fail(scope, "contract.overload_file", "the file declaration must have the declared visibility")
				return
			}
			if open := l.overloadOpens[target]; open.scope != "" && open.scope != scope.Text() {
				l.fail(scope, "contract.overload_file", "the file and open import descriptors must have the same visibility")
				return
			}
			if _, duplicate := l.overloadFiles[target]; duplicate {
				l.fail(decl, "contract.overload_file", "a declaration can have only one OverloadFile descriptor")
				return
			}
			if l.overloadFiles == nil {
				l.overloadFiles = make(map[*ast.Node]overloadFile)
			}
			l.overloadFiles[target] = overloadFile{number, scope.Text(), position}
			if len(args) == 5 && !l.readOverloadPrivateName(args[4], target, number, scope.Text()) {
				return
			}
		}
	}
}

func (l *lowerer) readOverloadPrivateName(arg, target *ast.Node, file int, scope string) bool {
	kind, name := l.overloadFileKey(target)
	if scope != "file" || arg.Kind != ast.KindLiteralType || name == nil {
		l.fail(arg, "contract.overload_file", "a projected name requires a directly declared file-private native binding")
		return false
	}
	literal := arg.AsLiteralTypeNode().Literal
	native := literal.Text()
	if literal.Kind != ast.KindStringLiteral || !compileSymbol(native) ||
		name.Text() != "__zi_file_"+strconv.Itoa(file)+"_"+native {
		l.fail(arg, "contract.overload_file", "the projected private name must match its native name and authored file")
		return false
	}
	if l.overloadNames == nil {
		l.overloadNames = make(map[*ast.Symbol]string)
	}
	symbol := l.check.GetSymbolAtLocation(name)
	if symbol == nil || l.overloadNames[symbol] != "" {
		l.fail(arg, "contract.overload_file", "the projected private name must identify one binding")
		return false
	}
	l.overloadNames[symbol] = native
	if kind == "type" && target.Kind == ast.KindVariableStatement {
		alias := l.wideEnumerationAlias(name.Text())
		if alias != nil {
			l.overloadNames[l.check.GetSymbolAtLocation(alias.Name())] = native
		}
	}
	return true
}

func overloadFileNumber(arg *ast.Node) int {
	if arg.Kind == ast.KindLiteralType {
		value := arg.AsLiteralTypeNode().Literal
		if value.Kind == ast.KindNumericLiteral {
			if number, err := strconv.Atoi(value.Text()); err == nil && number >= 0 {
				return number
			}
		}
	}
	return -1
}

func (l *lowerer) readOverloadLoad(statement, list, decl *ast.Node) {
	args := decl.Type().TypeArguments()
	if !l.nativeText || len(list.AsVariableDeclarationList().Declarations.Nodes) != 1 || list.Flags&ast.NodeFlagsConst == 0 ||
		statement.ModifierFlags()&ast.ModifierFlagsAmbient == 0 || statement.ModifierFlags()&ast.ModifierFlagsExport != 0 || len(args) != 4 {
		l.fail(decl, "contract.overload_file", "OverloadLoad requires a local ambient constant with child, parent, position and relative source path")
		return
	}
	child, parent, position := overloadFileNumber(args[0]), overloadFileNumber(args[1]), overloadFileNumber(args[2])
	if child <= 0 || parent < 0 || position <= 0 || child == parent || decl.Name().Kind != ast.KindIdentifier ||
		decl.Name().Text() != "__zi_overload_load_"+strconv.Itoa(child) {
		l.fail(decl, "contract.overload_file", "OverloadLoad requires distinct child and parent files and a positive authored position")
		return
	}
	if args[3].Kind != ast.KindLiteralType || args[3].AsLiteralTypeNode().Literal.Kind != ast.KindStringLiteral {
		l.fail(args[3], "contract.overload_file", "overload companion path must be a relative .zi string literal")
		return
	}
	request := args[3].AsLiteralTypeNode().Literal.Text()
	if len(request) >= 1024 || !strings.HasSuffix(request, ".zi") || len(request) < 4 || filepath.IsAbs(request) || strings.ContainsAny(request, "\\\"\x00\r\n:") {
		l.fail(args[3], "contract.overload_file", "overload companion path must be a relative .zi string literal")
		return
	}
	if _, duplicate := l.overloadLoads[child]; duplicate {
		l.fail(decl, "contract.overload_file", "an overload companion can have only one load site")
		return
	}
	if l.overloadLoads == nil {
		l.overloadLoads = make(map[int]overloadLoad)
	}
	l.overloadLoads[child] = overloadLoad{parent, position, request, decl}
}

func (l *lowerer) overloadFileLayout(nodes []*ast.Node, fragments map[*ast.Node]moduleOutput) ([][]overloadFilePart, bool) {
	if len(l.overloadLoads) == 0 {
		l.fail(l.file.AsNode(), "contract.overload_file", "authored positions require OverloadLoad descriptors")
		return nil, false
	}

	count := len(l.overloadLoads) + 1
	positions := make([]map[int]overloadFilePart, count)
	for file := range positions {
		positions[file] = make(map[int]overloadFilePart)
	}
	for file := 1; file < count; file++ {
		load, exists := l.overloadLoads[file]
		if !exists {
			l.fail(l.file.AsNode(), "contract.overload_file", "overload companion file numbers must be consecutive")
			return nil, false
		}
		if load.parent >= file {
			l.fail(load.site, "contract.overload_file", "an overload load parent must be an earlier file")
			return nil, false
		}
		if _, duplicate := positions[load.parent][load.position]; duplicate {
			l.fail(load.site, "contract.overload_file", "overload file positions must be unique")
			return nil, false
		}
		positions[load.parent][load.position] = overloadFilePart{load: file}
	}
	for _, node := range l.file.Statements.Nodes {
		if l.overloadFiles[node].scope != "" && fragments[node].text == "" {
			l.fail(node, "contract.overload_file", "overload file descriptor must target a native declaration")
			return nil, false
		}
	}
	var procedures []*ast.Node
	for _, node := range nodes {
		file := l.overloadFiles[node]
		if fragments[node].text == "" {
			continue
		}
		if node.Kind == ast.KindFunctionDeclaration {
			procedures = append(procedures, node)
		}
		if file.number >= count || file.position <= 0 {
			l.fail(node, "contract.overload_file", "overload file declarations require an authored position in a declared file")
			return nil, false
		}
		if _, duplicate := positions[file.number][file.position]; duplicate {
			l.fail(node, "contract.overload_file", "overload file positions must be unique")
			return nil, false
		}
		positions[file.number][file.position] = overloadFilePart{node: node}
	}
	layouts := make([][]overloadFilePart, count)
	for file, table := range positions {
		for rank := 1; rank <= len(table); rank++ {
			part, exists := table[rank]
			if !exists {
				l.fail(l.file.AsNode(), "contract.overload_file", "overload file positions must be consecutive")
				return nil, false
			}
			layouts[file] = append(layouts[file], part)
		}
	}
	nextFile, nextProcedure := 1, 0
	var checkOrder func(int, int) bool
	checkOrder = func(file, depth int) bool {
		for _, part := range layouts[file] {
			if part.load != 0 {
				load := l.overloadLoads[part.load]
				if part.load != nextFile || depth == 32 {
					l.fail(load.site, "contract.overload_file", "overload load numbers must follow authored depth-first order within the nesting limit")
					return false
				}
				nextFile++
				if !checkOrder(part.load, depth+1) {
					return false
				}
			} else if part.node.Kind == ast.KindFunctionDeclaration {
				if nextProcedure >= len(procedures) || part.node != procedures[nextProcedure] {
					l.fail(part.node, "contract.overload_file", "overload file order must preserve procedure declaration order")
					return false
				}
				nextProcedure++
			}
		}
		return true
	}
	if !checkOrder(0, 0) || nextFile != count {
		l.fail(l.file.AsNode(), "contract.overload_file", "overload companion files must form a connected load tree")
		return nil, false
	}
	return layouts, true
}

type overloadFilePart struct {
	node *ast.Node
	load int
}

func (l *lowerer) renderOverloadFiles(output *moduleOutput, nodes []*ast.Node, fragments map[*ast.Node]moduleOutput) bool {
	layout, ok := l.overloadFileLayout(nodes, fragments)
	if !ok {
		return false
	}
	paths := make([]string, len(layout))
	paths[0] = output.Path
	used := make(map[string]bool)
	for _, path := range l.outputs {
		used[path] = true
	}
	for file := 1; file < len(layout); file++ {
		load := l.overloadLoads[file]
		path := filepath.ToSlash(filepath.Join(filepath.Dir(paths[load.parent]), load.request))
		if !filepath.IsLocal(path) || used[path] {
			l.fail(load.site, "contract.overload_file", "overload companion path escapes the output package or collides with another output")
			return false
		}
		used[path], paths[file] = true, path
		output.companions = append(output.companions, moduleOutput{Source: output.Source, Path: path, loadOnly: true})
	}
	for file, parts := range layout {
		destination, text := output, &l.text
		var companion strings.Builder
		if file != 0 {
			destination, text = &output.companions[file-1], &companion
		}
		for _, part := range parts {
			if part.load != 0 {
				load := l.overloadLoads[part.load]
				text.WriteString("#load " + quoteZiran(load.request) + ";\n")
				destination.Lines = append(destination.Lines, l.span(load.site))
				continue
			}
			fragment := fragments[part.node]
			for _, imported := range fragment.imports {
				imported.generatedLine += len(destination.Lines)
				destination.imports = append(destination.imports, imported)
			}
			destination.Lines = append(destination.Lines, fragment.Lines...)
			output.pointerViews = append(output.pointerViews, fragment.pointerViews...)
			text.WriteString(fragment.text)
		}
		if file != 0 {
			destination.text = text.String()
		}
	}
	return true
}

func (l *lowerer) collectScalarOverloads() {
	l.scalarOverloads = l.scalarOverloadDeclarations(l.file.AsNode())
	if len(l.scalarOverloads) == 0 {
		if len(l.overloadFiles) != 0 || len(l.overloadLoads) != 0 {
			l.fail(l.file.AsNode(), "contract.overload_file", "OverloadFile requires a checked scalar overload group")
		}
		return
	}
	groups := make(map[string][]*ast.Node)
	for _, procedure := range l.file.Statements.Nodes {
		member, ok := l.scalarOverloads[procedure]
		if !ok {
			continue
		}
		file := l.overloadFiles[procedure]
		if file.scope != "" && file.scope != member.scope {
			l.fail(procedure, "contract.overload_file", "the file and overload descriptors must have the same visibility")
			return
		}
		ordinal := 1
		for _, prior := range groups[member.name] {
			if (member.scope == "file" || l.scalarOverloads[prior].scope == "file") && file.number != l.overloadFiles[prior].number {
				continue
			}
			ordinal++
		}
		expected := fmt.Sprintf("%s__overload_%d", member.name, ordinal)
		if l.declaredName(procedure.Name()) != expected {
			l.fail(procedure.Name(), "contract.scalar_overload", "expected native overload member "+expected+" in declaration order")
			return
		}
		if _, exported := l.programExports[procedure]; exported {
			l.fail(procedure, "contract.scalar_overload", "an overload member cannot have a ProgramExport descriptor")
			return
		}
		groups[member.name] = append(groups[member.name], procedure)
	}
	for _, procedure := range l.file.Statements.Nodes {
		if procedure.Kind != ast.KindFunctionDeclaration || procedure.Name() == nil {
			continue
		}
		file := l.overloadFiles[procedure]
		member, grouped := l.scalarOverloads[procedure]
		name, scope := l.declaredName(procedure.Name()), file.scope
		if grouped {
			name, scope = member.name, member.scope
		} else if scope == "" && procedure.ModifierFlags()&ast.ModifierFlagsExport == 0 {
			scope = "file"
		}
		partner := false
		for _, other := range groups[name] {
			if other == procedure || (scope == "file" || l.scalarOverloads[other].scope == "file") && file.number != l.overloadFiles[other].number {
				continue
			}
			if !grouped {
				l.fail(procedure, "contract.scalar_overload", "a procedure cannot share the name of a native overload group in its scope")
				return
			}
			partner = true
		}
		if grouped && !partner {
			l.fail(procedure, "contract.scalar_overload", "a native overload requires at least two declarations in its scope")
			return
		}
	}
}

func (l *lowerer) scalarOverloadDeclarations(file *ast.Node) map[*ast.Node]scalarOverload {
	var overloads map[*ast.Node]scalarOverload
	for _, node := range file.Statements() {
		if node.Kind != ast.KindVariableStatement {
			continue
		}
		for _, decl := range node.AsVariableStatement().DeclarationList.AsVariableDeclarationList().Declarations.Nodes {
			if !l.contractType(decl.Type(), "ScalarOverload") {
				continue
			}
			member, ok := l.readScalarOverload(decl)
			if !ok {
				return nil
			}
			if _, duplicate := overloads[member.procedure]; duplicate {
				l.fail(decl, "contract.scalar_overload", "a procedure can have only one ScalarOverload descriptor")
				return nil
			}
			if overloads == nil {
				overloads = make(map[*ast.Node]scalarOverload)
			}
			overloads[member.procedure] = member
		}
	}
	return overloads
}

func (l *lowerer) nativeOverloadModule(node *ast.Node) bool {
	file := ast.GetSourceFileOfNode(node)
	return file != nil && file.IsDeclarationFile && l.nativeModules[file.FileName().AsString()] != ""
}

func (l *lowerer) readScalarOverload(decl *ast.Node) (scalarOverload, bool) {
	invalid := func(node *ast.Node, message string) (scalarOverload, bool) {
		l.fail(node, "contract.scalar_overload", message)
		return scalarOverload{}, false
	}
	list := decl.Parent
	statement := list.Parent
	if list.Flags&ast.NodeFlagsConst == 0 || statement.ModifierFlags()&ast.ModifierFlagsAmbient == 0 || statement.Parent.Kind != ast.KindSourceFile {
		return invalid(decl, "ScalarOverload requires a module-scope ambient constant")
	}
	args := decl.Type().TypeArguments()
	if len(args) != 3 || args[0].Kind != ast.KindTypeQuery || args[1].Kind != ast.KindLiteralType || args[2].Kind != ast.KindLiteralType {
		return invalid(decl, "ScalarOverload requires typeof a scalar procedure, its native name and its scope")
	}
	name, scope := args[1].AsLiteralTypeNode().Literal, args[2].AsLiteralTypeNode().Literal
	if name.Kind != ast.KindStringLiteral || !compileSymbol(name.Text()) || strings.HasPrefix(name.Text(), "__ts_") || strings.HasPrefix(name.Text(), "__tsx_") {
		return invalid(name, "the overload name must be a native identifier string literal")
	}
	if scope.Kind != ast.KindStringLiteral {
		return invalid(scope, "the overload scope must be file, module, package or export")
	}
	switch scope.Text() {
	case "file", "module", "package", "export":
	default:
		return invalid(scope, "the overload scope must be file, module, package or export")
	}
	query := args[0].AsTypeQueryNode().ExprName
	procedure := l.declarationForName(query)
	native := l.nativeOverloadModule(statement.Parent)
	if procedure == nil || procedure.Kind != ast.KindFunctionDeclaration || procedure.Body() == nil && !native || procedure.Parent != statement.Parent || len(procedure.TypeParameters()) != 0 || len(procedure.Parameters()) == 0 || procedure.AsFunctionDeclaration().AsteriskToken != nil || procedure.ModifierFlags()&ast.ModifierFlagsAsync != 0 {
		return invalid(query, "the overload member must be a local non-generic procedure with scalar parameters")
	}
	for _, node := range procedure.Parameters() {
		param := node.AsParameterDeclaration()
		typ := param.Type
		for typ != nil && typ.Kind == ast.KindParenthesizedType {
			typ = typ.Type()
		}
		if param.Name().Kind != ast.KindIdentifier || param.Name().Text() == "this" || typ == nil || param.Initializer != nil || param.QuestionToken != nil || param.DotDotDotToken != nil || !l.nativeScalarConstraint(typ) || typ.Kind == ast.KindBigIntKeyword {
			return invalid(node, "the overload parameter requires an explicit native scalar type and no default")
		}
	}
	result := procedure.Type()
	for result != nil && result.Kind == ast.KindParenthesizedType {
		result = result.Type()
	}
	if result == nil || result.Kind != ast.KindVoidKeyword && (!l.nativeScalarConstraint(result) || result.Kind == ast.KindBigIntKeyword) {
		return invalid(procedure, "the overload result requires an explicit native scalar or void type")
	}
	exported := scope.Text() == "export" || scope.Text() == "package"
	if exported != (statement.ModifierFlags()&ast.ModifierFlagsExport != 0) || exported != (procedure.ModifierFlags()&ast.ModifierFlagsExport != 0) {
		return invalid(scope, "the overload procedure and descriptor must have the declared visibility")
	}
	return scalarOverload{procedure, name.Text(), scope.Text(), l.typeNode(result)}, l.err == nil
}

func (l *lowerer) lowerScalarOverloadCall(node *ast.Node, name string) string {
	open := name == "nativeOpenOverload"
	args := node.Arguments()
	if len(args) < 2 || len(node.TypeArguments()) != 0 || args[0].Kind != ast.KindArrayLiteralExpression {
		return l.fail(node, "contract.overload_call", name+" requires an array of ScalarOverload declarations and positional arguments")
	}
	members := args[0].AsArrayLiteralExpression().Elements.Nodes
	if len(members) == 0 {
		return l.fail(args[0], "contract.overload_call", name+" requires at least one overload member")
	}
	seen := make(map[*ast.Node]bool)
	procedures := make([]*ast.Node, 0, len(members))
	var target, result, group string
	var owner *ast.Node
	for _, item := range members {
		var binding, importName *ast.Node
		var prefix string
		switch item.Kind {
		case ast.KindIdentifier:
			binding = item
			ref := l.reference(item)
			if dot := strings.LastIndexByte(ref, '.'); dot >= 0 {
				prefix = ref[:dot+1]
				importName = item
			}
		case ast.KindPropertyAccessExpression:
			binding = item.Name()
			importName = item.Expression()
			alias := l.imports[l.check.GetSymbolAtLocation(importName)]
			if alias == "" || strings.Contains(alias, ".") || item.Flags&ast.NodeFlagsOptionalChain != 0 {
				return l.fail(item, "contract.overload_call", "an imported overload member must use its module namespace")
			}
			prefix = alias + "."
		default:
			return l.fail(item, "contract.overload_call", "expected a reference to a ScalarOverload declaration")
		}
		decl := l.declarationForName(binding)
		if decl == nil || decl.Kind != ast.KindVariableDeclaration || !l.contractType(decl.Type(), "ScalarOverload") {
			return l.fail(item, "contract.overload_call", "expected a reference to a ScalarOverload declaration")
		}
		member, ok := l.readScalarOverload(decl)
		if !ok {
			return ""
		}
		if seen[member.procedure] {
			return l.fail(item, "contract.overload_call", "an overload member can appear only once")
		}
		if !l.directScalarOverloadReference(importName, member.procedure.Parent) {
			return l.fail(item, "contract.overload_call", "an overload member must reference its declaring module directly")
		}
		if importName != nil {
			edge, opened := l.overloadOpens[l.scalarOverloadImport(importName)]
			if open && (!opened || item.Kind != ast.KindPropertyAccessExpression) || !open && edge.form == "open" {
				return l.fail(item, "contract.overload_call", "the overload member requires the declared open or qualified namespace")
			}
		}
		seen[member.procedure] = true
		procedures = append(procedures, member.procedure)
		if target == "" {
			target, group, owner = prefix+member.name, member.name, member.procedure.Parent
		} else if group != member.name || !open && (target != prefix+member.name || owner != member.procedure.Parent) {
			return l.fail(item, "contract.overload_call", "symbolic overload members must share a native declaration group")
		}
		if len(member.procedure.Parameters()) == len(args)-1 {
			if result != "" && result != member.result {
				return l.fail(item, "contract.overload_call", "symbolic overload members for this argument count must share a result type")
			}
			result = member.result
		}
	}
	complete := true
	if open || owner == l.file.AsNode() {
		target = group
		local := l.file.AsNode()
		complete = l.completeScalarOverload(local, group, l.overloadFiles[l.overloadCaller].number, &procedures)
		seen := map[*ast.Node]bool{local: true}
		for _, imported := range l.file.Statements.Nodes {
			if _, opened := l.overloadOpens[imported]; !opened || !complete {
				continue
			}
			resolved := l.program.GetResolvedModuleFromModuleSpecifier(l.file, imported.AsImportDeclaration().ModuleSpecifier)
			module := l.program.GetSourceFile(resolved.ResolvedFileName)
			if module != nil && !seen[module.AsNode()] {
				seen[module.AsNode()] = true
				complete = l.completeScalarOverload(module.AsNode(), group, 0, &procedures)
			}
		}
	} else {
		complete = l.completeScalarOverload(owner, group, 0, &procedures)
	}
	if !complete || len(procedures) != 0 {
		return l.fail(args[0], "contract.overload_call", name+" requires the complete visible group in declaration order")
	}
	if result == "" {
		return l.fail(node, "contract.overload_call", "no native overload member has this argument count")
	}
	arguments := make([]string, 0, len(args)-1)
	for _, arg := range args[1:] {
		if arg.Kind == ast.KindSpreadElement {
			return l.fail(arg, "contract.overload_call", name+" requires positional arguments")
		}
		arguments = append(arguments, l.expression(arg))
	}
	return target + "(" + strings.Join(arguments, ", ") + ")"
}

func (l *lowerer) directScalarOverloadReference(name, owner *ast.Node) bool {
	if name == nil {
		return owner == l.file.AsNode()
	}
	imported := l.scalarOverloadImport(name)
	if imported == nil {
		return false
	}
	resolution := l.program.GetResolvedModuleFromModuleSpecifier(l.file, imported.AsImportDeclaration().ModuleSpecifier)
	return resolution.IsResolved() && resolution.ResolvedFileName == ast.GetSourceFileOfNode(owner).FileName()
}

func (l *lowerer) scalarOverloadImport(name *ast.Node) *ast.Node {
	symbol := l.check.GetSymbolAtLocation(name)
	if symbol == nil || len(symbol.Declarations()) != 1 {
		return nil
	}
	for node := symbol.Declarations()[0]; node != nil; node = node.Parent {
		if node.Kind == ast.KindImportDeclaration {
			return node
		}
	}
	return nil
}

func (l *lowerer) completeScalarOverload(owner *ast.Node, group string, file int, procedures *[]*ast.Node) bool {
	local := owner == l.file.AsNode()
	overloads := l.scalarOverloads
	if !local {
		overloads = l.scalarOverloadDeclarations(owner)
	}
	for _, procedure := range owner.Statements() {
		member, ok := overloads[procedure]
		if !ok || member.name != group {
			continue
		}
		if local && member.scope == "file" && l.overloadFiles[procedure].number != file {
			continue
		}
		if !local && member.scope != "export" {
			if member.scope != "package" {
				continue
			}
			// Native declarations are already projected for this requester.
			// The common checker still checks the original native visibility.
			if !l.nativeOverloadModule(owner) {
				viewer, declaring := l.overloadPackage(l.file.AsNode()), l.overloadPackage(owner)
				if l.err != nil {
					return false
				}
				if viewer != declaring {
					continue
				}
			}
		}
		if len(*procedures) == 0 || (*procedures)[0] != procedure {
			return false
		}
		*procedures = (*procedures)[1:]
	}
	return true
}

func (l *lowerer) overloadPackage(source *ast.Node) string {
	if !l.overloadPackagesRead {
		l.overloadPackagesRead = true
		if mapPath := os.Getenv("ZIRAN_PACKAGE_MAP"); mapPath != "" {
			data, err := os.ReadFile(mapPath)
			if err != nil {
				return l.fail(l.file.AsNode(), "contract.overload_package", "cannot read the active native package map: "+err.Error())
			}
			l.overloadPackageRoots = make([]overloadPackageRoot, 0)
			for _, line := range strings.Split(string(data), "\n") {
				fields := strings.Split(strings.TrimSuffix(line, "\r"), "\t")
				if len(fields) != 3 || fields[0] != "P" {
					continue
				}
				if root, err := canonicalMapDirectory(fields[2]); err == nil {
					l.overloadPackageRoots = append(l.overloadPackageRoots, overloadPackageRoot{root, fields[1]})
				}
			}
		}
	}
	if l.overloadPackageRoots == nil {
		return ""
	}
	file := ast.GetSourceFileOfNode(source).FileName().AsString()
	path, err := filepath.EvalSymlinks(file)
	if err != nil {
		return l.fail(l.file.AsNode(), "contract.overload_package", "cannot resolve the native package for "+file+": "+err.Error())
	}
	path = filepath.ToSlash(path)
	var owner string
	var length int
	for _, root := range l.overloadPackageRoots {
		if len(root.path) > length && strings.HasPrefix(path, strings.TrimSuffix(root.path, "/")+"/") {
			owner, length = root.owner, len(root.path)
		}
	}
	if owner == "" {
		return l.fail(l.file.AsNode(), "contract.overload_package", "overload source is outside the active native package graph: "+file)
	}
	return owner
}
