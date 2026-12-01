package main

import (
	"fmt"
	"go/ast"
	"go/parser"
	"go/token"
	"go/types"
	"path/filepath"
	"sort"
	"strings"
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
	compiled     types.Importer
	packages     map[string]nativePackageSource
	checked      map[string]*types.Package
	files        map[*types.Package][]*ast.File
	initializers map[*types.Package][]*types.Initializer
	loading      map[string]bool
	fset         *token.FileSet
	info         *types.Info
	sizes        types.Sizes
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
	s.initializers[pkg] = append([]*types.Initializer(nil), s.info.InitOrder...)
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
	// Reserve authored module stems before assigning compact internal identities.
	// A sequence over sorted canonical package/file keys is collision-free and
	// avoids overflowing backend names when generic specializations add suffixes.
	used := make(map[string]bool)
	for _, file := range c.files {
		input := c.fset.Position(file.Pos()).Filename
		name := sourceName(input, sourceOf(file))
		used[strings.ToLower(strings.TrimSuffix(filepath.Base(name), ".zi"))] = true
	}
	type retainedFile struct {
		file  *ast.File
		pkg   *types.Package
		input string
	}
	var retained []retainedFile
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
		retained = append(retained, retainedFile{&clone, pkg, filepath.Base(c.fset.Position(original.Pos()).Filename)})
	}
	sort.Slice(retained, func(i, j int) bool {
		a, b := retained[i], retained[j]
		return a.pkg.Path()+"/"+a.input < b.pkg.Path()+"/"+b.input
	})
	next := 0
	for _, item := range retained {
		name := ""
		for {
			name = fmt.Sprintf("go_dep_%d", next)
			next++
			if !used[name] {
				break
			}
		}
		used[name] = true
		c.dependencyPaths[item.file] = fmt.Sprintf("go_deps/%s/%s.zi", item.pkg.Path(), name)
		c.dependencyPackages[item.file] = item.pkg
		c.files = append(c.files, item.file)
	}
}
