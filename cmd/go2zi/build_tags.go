package main

import (
	"fmt"
	"strings"
)

type buildTagsFlag string

func (v *buildTagsFlag) String() string { return string(*v) }

func (v *buildTagsFlag) Set(value string) error {
	if _, err := parseBuildTags(value); err != nil {
		return err
	}
	*v = buildTagsFlag(value)
	return nil
}

func parseBuildTags(value string) ([]string, error) {
	var tags []string
	if !strings.ContainsAny(value, " '") {
		for _, tag := range strings.Split(value, ",") {
			if tag != "" {
				tags = append(tags, tag)
			}
		}
		return tags, nil
	}
	space := func(c byte) bool { return c == ' ' || c == '\t' || c == '\n' || c == '\r' }
	for len(value) != 0 {
		for len(value) != 0 && space(value[0]) {
			value = value[1:]
		}
		if value == "" {
			break
		}
		if value[0] == '\'' || value[0] == '"' {
			quote := value[0]
			value = value[1:]
			end := strings.IndexByte(value, quote)
			if end < 0 {
				return nil, fmt.Errorf("unterminated %c string", quote)
			}
			tags = append(tags, value[:end])
			value = value[end+1:]
		} else {
			end := 0
			for end < len(value) && !space(value[end]) {
				end++
			}
			tags = append(tags, value[:end])
			value = value[end:]
		}
	}
	return tags, nil
}
