package main

import (
	"os"
	"path/filepath"
	"strings"
)

// Generated prelude modules belong to one conversion, never its input graph.
// Their names are reserved by withPreludeRoots. Remove previous conversion
// rows before discovery, even if their generated files no longer exist.
func withoutPreludeModules(text string) (string, error) {
	entries, err := preludeEmbedded.ReadDir("prelude")
	if err != nil {
		return "", err
	}
	names := make(map[string]bool)
	for _, entry := range entries {
		if !entry.IsDir() && strings.HasSuffix(entry.Name(), ".ts") {
			names[preludeFilePrefix+strings.TrimSuffix(entry.Name(), ".ts")] = true
		}
	}
	var result strings.Builder
	for _, line := range strings.SplitAfter(text, "\n") {
		fields := strings.Split(strings.TrimSuffix(line, "\n"), "\t")
		if len(fields) == 4 && fields[0] == "M" && fields[1] == "root" && names[fields[2]] {
			continue
		}
		result.WriteString(line)
	}
	return result.String(), nil
}

func missingRows(text, block string) string {
	seen := make(map[string]bool)
	for _, line := range strings.Split(text, "\n") {
		seen[line] = true
	}
	var result strings.Builder
	for _, line := range strings.Split(block, "\n") {
		if line != "" && !seen[line] {
			result.WriteString(line)
			result.WriteByte('\n')
			seen[line] = true
		}
	}
	return result.String()
}

func appendMapRows(text, rows string) string {
	missing := missingRows(text, rows)
	if missing == "" {
		return text
	}
	if text != "" && !strings.HasSuffix(text, "\n") {
		text += "\n"
	}
	return text + missing
}

func temporaryPackageMap(text string) (string, error) {
	file, err := os.CreateTemp("", "ts2zi-map-")
	if err != nil {
		return "", err
	}
	path := file.Name()
	_, writeErr := file.WriteString(text)
	closeErr := file.Close()
	if writeErr != nil || closeErr != nil {
		os.Remove(path)
		if writeErr != nil {
			return "", writeErr
		}
		return "", closeErr
	}
	return path, nil
}

func copyPreludePackageMap(path string) (string, error) {
	data, err := os.ReadFile(path)
	if err != nil {
		return "", err
	}
	text, err := withoutPreludeModules(string(data))
	if err != nil {
		return "", err
	}
	return temporaryPackageMap(text)
}

func canonicalMapDirectory(path string) (string, error) {
	absolute, err := filepath.Abs(path)
	if err != nil {
		return "", err
	}
	resolved, err := filepath.EvalSymlinks(absolute)
	if err != nil {
		return "", err
	}
	return filepath.ToSlash(resolved), nil
}

// Only the private discovery copy receives this temporary requester root.
func declarePreludeDirectory(mapPath, directory string) error {
	if mapPath == "" {
		return nil
	}
	directory, err := canonicalMapDirectory(directory)
	if err != nil {
		return err
	}
	data, err := os.ReadFile(mapPath)
	if err != nil {
		return err
	}
	text := appendMapRows(string(data), "P\troot\t"+directory+"\n")
	return os.WriteFile(mapPath, []byte(text), 0600)
}

// Publish the consumer map in the same atomic directory rename as its checked
// sources. The checker receives a separate map pointing at the live stage.
// Neither success nor failure changes the selected input package snapshot.
func declarePreludeStage(mapPath, stage, publish string, modules []moduleOutput, preludeDirectory string) (string, error) {
	if mapPath == "" {
		return "", nil
	}
	data, err := os.ReadFile(mapPath)
	if err != nil {
		return "", err
	}
	base, err := withoutPreludeModules(string(data))
	if err != nil {
		return "", err
	}
	consumer := base
	if preludeDirectory != "" {
		directory, err := canonicalMapDirectory(preludeDirectory)
		if err != nil {
			return "", err
		}
		consumer = strings.ReplaceAll(consumer, "P\troot\t"+directory+"\n", "")
	}
	stage, err = canonicalMapDirectory(stage)
	if err != nil {
		return "", err
	}
	parent, err := canonicalMapDirectory(filepath.Dir(publish))
	if err != nil {
		return "", err
	}
	publish = filepath.ToSlash(filepath.Join(parent, filepath.Base(publish)))
	stageRows := "P\troot\t" + stage + "\n"
	consumerRows := "P\troot\t" + publish + "\n"
	for _, module := range modules {
		if module.injected {
			name := strings.TrimSuffix(filepath.ToSlash(module.Path), ".zi")
			stageRows += "M\troot\t" + name + "\t" + stage + "/" + filepath.ToSlash(module.Path) + "\n"
			consumerRows += "M\troot\t" + name + "\t" + publish + "/" + filepath.ToSlash(module.Path) + "\n"
		}
	}
	if err := os.WriteFile(filepath.Join(stage, "package-map.tsv"), []byte(appendMapRows(consumer, consumerRows)), 0600); err != nil {
		return "", err
	}
	return temporaryPackageMap(appendMapRows(base, stageRows))
}
