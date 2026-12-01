package main

import (
	"crypto/sha256"
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"go/types"
	"path/filepath"
	"sort"
)

type nativePackageSource struct {
	ImportPath, Export, Dir, GoVersion string
	GoFiles                            []string
	Standard                           bool
	Module                             *struct {
		Main      bool
		GoVersion string
		Replace   *struct{ Path string }
	}
}

type checkedSourceImporter struct {
	compiled types.Importer
	packages map[string]nativePackageSource
	checked  map[string]*types.Package
	files    map[*types.Package][]*ast.File
	loading  map[string]bool
	fset     *token.FileSet
	info     *types.Info
	sizes    types.Sizes
}

func (s *checkedSourceImporter) Import(name string) (*types.Package, error) {
	if pkg := s.checked[name]; pkg != nil {
		return pkg, nil
	}
	source, found := s.packages[name]
	if name == "unsafe" || found && source.Standard {
		return s.compiled.Import(name)
	}
	if !found {
		return nil, fmt.Errorf("native dependency %q has no selected Go source metadata", name)
	}
	if s.loading[name] {
		return nil, fmt.Errorf("source dependency cycle at %q", name)
	}
	s.loading[name] = true
	defer delete(s.loading, name)
	var files []*ast.File
	for _, name := range source.GoFiles {
		file, err := parser.ParseFile(s.fset, filepath.Join(source.Dir, name), nil, parser.ParseComments|parser.SkipObjectResolution)
		if err != nil {
			return nil, parseDiagnostic(err)
		}
		files = append(files, file)
	}
	if len(files) == 0 {
		return nil, fmt.Errorf("native dependency %q has no selected Go source", name)
	}
	version := source.GoVersion
	if version == "" && source.Module != nil && source.Module.GoVersion != "" {
		version = "go" + source.Module.GoVersion
	}
	config := types.Config{Importer: s, Sizes: s.sizes, GoVersion: version}
	pkg, err := config.Check(name, s.fset, files, s.info)
	if err != nil {
		return nil, err
	}
	s.checked[name] = pkg
	s.files[pkg] = files
	return pkg, nil
}

func (c *converter) packageObject(obj types.Object) bool {
	return obj != nil && obj.Pkg() != nil && obj.Parent() == obj.Pkg().Scope()
}

func (c *converter) localPackage(pkg *types.Package) bool {
	return pkg != nil && (pkg == c.pkg || c.dependencies != nil && c.dependencies.files[pkg] != nil)
}

// Collect checked declaration dependencies, retaining complete declaration
// groups so inherited constants and iota keep their authored meaning.
func (c *converter) collectNativeDependencies() {
	if c.dependencies == nil {
		return
	}
	declarations := make(map[types.Object]ast.Decl)
	owners := make(map[ast.Decl]*ast.File)
	packages := make(map[*ast.File]*types.Package)
	for pkg, files := range c.dependencies.files {
		for _, file := range files {
			packages[file] = pkg
			for _, decl := range file.Decls {
				owners[decl] = file
				switch d := decl.(type) {
				case *ast.FuncDecl:
					declarations[c.object(d.Name)] = decl
				case *ast.GenDecl:
					for _, spec := range d.Specs {
						switch v := spec.(type) {
						case *ast.TypeSpec:
							declarations[c.object(v.Name)] = decl
						case *ast.ValueSpec:
							for _, id := range v.Names {
								declarations[c.object(id)] = decl
							}
						}
					}
				}
			}
		}
	}
	selected := make(map[ast.Decl]bool)
	activated := make(map[*types.Package]bool)
	var visit func(ast.Node)
	var selectDecl func(ast.Decl)
	var activate func(*types.Package)
	activate = func(pkg *types.Package) {
		if activated[pkg] || c.dependencies.files[pkg] == nil {
			return
		}
		activated[pkg] = true
		// Every imported package initializes, including side-effect imports and
		// packages whose only use is a type. Do not discard observable startup.
		for _, imported := range pkg.Imports() {
			activate(imported)
		}
		for _, file := range c.dependencies.files[pkg] {
			for _, decl := range file.Decls {
				if fn, ok := decl.(*ast.FuncDecl); ok && fn.Name.Name == "init" {
					selectDecl(decl)
				}
				if vars, ok := decl.(*ast.GenDecl); ok && vars.Tok == token.VAR {
					selectDecl(decl)
				}
			}
		}
	}
	selectDecl = func(decl ast.Decl) {
		if decl == nil || selected[decl] {
			return
		}
		selected[decl] = true
		activate(packages[owners[decl]])
		// Native package startup ordering has no implementation yet. Constants
		// and zero initialization are safe; reject runtime initializers rather
		// than emit them in an arbitrary module order.
		if vars, ok := decl.(*ast.GenDecl); ok && vars.Tok == token.VAR {
			for _, spec := range vars.Specs {
				for _, value := range spec.(*ast.ValueSpec).Values {
					if c.info.Types[value].Value == nil {
						c.fail(value, "native dependency package initializer requires checked package startup")
					}
				}
			}
		}
		visit(decl)
		if group, ok := decl.(*ast.GenDecl); ok && group.Tok == token.TYPE {
			for _, spec := range group.Specs {
				if named, ok := c.object(spec.(*ast.TypeSpec).Name).Type().(*types.Named); ok {
					// The checked method set must remain available for interface
					// dispatch even when no explicit selector names the method.
					for i := 0; i < named.NumMethods(); i++ {
						selectDecl(declarations[named.Method(i)])
					}
				}
			}
		}
	}
	visit = func(node ast.Node) {
		ast.Inspect(node, func(n ast.Node) bool {
			if id, ok := n.(*ast.Ident); ok {
				selectDecl(declarations[c.info.Uses[id]])
			}
			return true
		})
	}
	for _, imported := range c.pkg.Imports() {
		activate(imported)
	}
	for _, file := range c.files {
		visit(file)
	}
	var files []*ast.File
	for original, pkg := range packages {
		clone := *original
		clone.Decls = nil
		for _, decl := range original.Decls {
			if selected[decl] {
				clone.Decls = append(clone.Decls, decl)
			}
		}
		if len(clone.Decls) == 0 {
			continue
		}
		copy := &clone
		input := filepath.Base(c.fset.Position(original.Pos()).Filename)
		identity := sha256.Sum256([]byte(pkg.Path() + "/" + input))
		// Ziran module identity includes the file stem, even across folders.
		// Equal Go filenames in different packages need distinct module stems.
		c.dependencyPaths[copy] = fmt.Sprintf("go_deps/%s/go_dependency_%x.zi", pkg.Path(), identity)
		files = append(files, copy)
	}
	sort.Slice(files, func(i, j int) bool { return c.dependencyPaths[files[i]] < c.dependencyPaths[files[j]] })
	c.files = append(c.files, files...)
}
