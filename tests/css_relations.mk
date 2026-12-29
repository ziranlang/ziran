include Makefile
CSS_RELATIONS_TEST ?= /tmp/ziran-css-relations-test
CSS_RELATIONS_SRCS := src/ui/css/stylesheet.c \
	src/ui/css/computed.c \
	src/ui/css/selectors.c \
	src/ui/css/values.c \
	src/ui/css/logical.c \
	src/ui/css/color.c \
	src/ui/css/supports.c \
	src/ui/css/gradient.c \
	src/ui/css/grid.c \
	src/ui/css/grid_values.c \
	src/ui/css/tree_selectors.c \
	src/ui/css/border.c \
	src/ui/css/corner.c \
	src/ui/css/background.c \
	src/ui/css/font.c \
	src/ui/css/outline.c \
	src/ui/css/shadow_values.c \
	src/ui/css/text_decoration.c \
	src/ui/css/numeric.c \
	src/ui/css/syntax.c \
	src/ui/css/declarations.c \
	src/ui/css/typography.c \
	src/ui/css/shadows.c \
	src/ui/css/media.c \
	src/ui/css/motion.c \
	src/ui/css/motion_spec.c \
	src/ui/css/motion_values.c
$(CSS_RELATIONS_TEST): $(CSS_RELATIONS_SRCS) tests/css_relations_test.c src/ui/css/css.h src/ui/css/internal.h
	tests/standalone-cc -std=gnu11 -O1 -g -Wall -Wextra -Werror $(CSS_RELATIONS_FLAGS) -Isrc -o $@ $(filter %.c,$^) -lm
