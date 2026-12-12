#include "internal.h"
#include <string.h>

static int peek(const HtmlParser *parser, size_t distance) {
  return distance < parser->length - parser->cursor
             ? (unsigned char)parser->input[parser->cursor + distance]
             : -1;
}

static int alpha(int byte) {
  return (byte >= 'A' && byte <= 'Z') || (byte >= 'a' && byte <= 'z');
}

static int prefix(const HtmlParser *parser, size_t offset, const char *text, int fold) {
  while (*text) {
    int byte = peek(parser, offset++);
    if (byte < 0 || (fold ? html_ascii_lower(byte) : byte) != (unsigned char)*text++) {
      return 0;
    }
  }
  return 1;
}

static const char *finish_buffer(HtmlParser *parser) {
  const char *text = html_copy(parser, parser->buffer, parser->buffer_length);
  parser->buffer_length = 0;
  return text;
}

static HtmlToken data_token(HtmlParser *parser, HtmlTokenType type) {
  size_t length = parser->buffer_length;
  return (HtmlToken){
      .type = type, .data = finish_buffer(parser), .data_length = length};
}

static void append_character(HtmlParser *parser, int byte) {
  if (!byte) {
    html_append_codepoint(parser, 0xfffd);
  } else {
    html_append_byte(parser, byte);
  }
}

static int name_end(int byte) {
  return byte < 0 || html_space(byte) || byte == '/' || byte == '>';
}

static void skip_spaces(HtmlParser *parser) {
  while (html_space(peek(parser, 0))) {
    parser->cursor++;
  }
}

static const char *read_name(HtmlParser *parser, int attribute) {
  int byte;
  while (!name_end(byte = peek(parser, 0))) {
    if (attribute && byte == '=' && parser->buffer_length) {
      break;
    }
    parser->cursor++;
    append_character(parser, html_ascii_lower(byte));
  }
  return finish_buffer(parser);
}

static const char *read_attribute_value(HtmlParser *parser) {
  skip_spaces(parser);
  int quote = peek(parser, 0);
  if (quote == '\'' || quote == '"') {
    parser->cursor++;
  } else {
    quote = 0;
  }
  int byte;
  while ((byte = peek(parser, 0)) >= 0) {
    if (quote ? byte == quote : html_space(byte) || byte == '>') {
      if (quote) {
        parser->cursor++;
      }
      break;
    }
    parser->cursor++;
    if (byte == '&') {
      html_read_reference(parser, 1);
    } else {
      append_character(parser, byte);
    }
  }
  return finish_buffer(parser);
}

static HtmlToken tag(HtmlParser *parser, HtmlTokenType type) {
  HtmlToken token = {.type = type, .name = read_name(parser, 0)};
  HtmlAttribute *last = NULL;
  for (;;) {
    skip_spaces(parser);
    int byte = peek(parser, 0);
    if (byte < 0) {
      return (HtmlToken){.type = HTML_TOKEN_EOF};
    }
    if (byte == '>') {
      parser->cursor++;
      html_prepare_attributes(parser, token.name, token.attributes);
      return token;
    }
    if (byte == '/') {
      parser->cursor++;
      if (peek(parser, 0) == '>') {
        parser->cursor++;
        token.self_closing = 1;
        html_prepare_attributes(parser, token.name, token.attributes);
        return token;
      }
      continue;
    }
    const char *name = read_name(parser, 1);
    skip_spaces(parser);
    const char *value = "";
    if (peek(parser, 0) == '=') {
      parser->cursor++;
      value = read_attribute_value(parser);
    }
    const HtmlAttribute *seen = token.attributes;
    while (seen && strcmp(seen->name, name)) {
      seen = seen->next;
    }
    if (type == HTML_TOKEN_START && !seen) {
      HtmlAttribute *attribute = html_allocate(parser, sizeof *attribute);
      *attribute = (HtmlAttribute){.name = name, .value = value};
      if (last) {
        last->next = attribute;
      } else {
        token.attributes = attribute;
      }
      last = attribute;
    }
  }
}

static HtmlToken comment(HtmlParser *parser, int bogus) {
  if (!bogus && peek(parser, 0) == '-') {
    if (peek(parser, 1) == '>') {
      parser->cursor++;
    }
  }
  if (!bogus && peek(parser, 0) == '>') {
    parser->cursor++;
    return (HtmlToken){.type = HTML_TOKEN_COMMENT, .data = ""};
  }
  int byte;
  while ((byte = peek(parser, 0)) >= 0) {
    if (bogus && byte == '>') {
      parser->cursor++;
      break;
    }
    if (!bogus && byte == '-' && peek(parser, 1) == '-') {
      if (peek(parser, 2) == '>') {
        parser->cursor += 3;
        break;
      }
      if (peek(parser, 2) == '!' && peek(parser, 3) == '>') {
        parser->cursor += 4;
        break;
      }
    }
    if (!bogus && byte == '-' &&
        (peek(parser, 1) < 0 || (peek(parser, 1) == '-' && peek(parser, 2) < 0))) {
      parser->cursor = parser->length;
      break;
    }
    parser->cursor++;
    append_character(parser, byte);
  }
  return data_token(parser, HTML_TOKEN_COMMENT);
}

static HtmlToken instruction(HtmlParser *parser) {
  size_t question = parser->cursor++;
  size_t start = parser->cursor;
  int byte = peek(parser, 0);
  if (byte < 0) {
    return (HtmlToken){.type = HTML_TOKEN_EOF};
  }
  if (!alpha(byte) && byte != '_') {
    parser->cursor = question;
    return comment(parser, 1);
  }
  do {
    parser->cursor++;
    byte = peek(parser, 0);
  } while (alpha(byte) || (byte >= '0' && byte <= '9') || byte == '-' || byte == '_');
  if (byte < 0) {
    return (HtmlToken){.type = HTML_TOKEN_EOF};
  }
  const char *name = html_copy(parser, parser->input + start, parser->cursor - start);
  if ((!html_space(byte) && byte != '?' && byte != '>') ||
      html_ascii_equal(name, "xml") || html_ascii_equal(name, "xml-stylesheet")) {
    parser->cursor = question;
    return comment(parser, 1);
  }
  skip_spaces(parser);
  while ((byte = peek(parser, 0)) >= 0) {
    parser->cursor++;
    if (byte == '>' || (byte == '?' && peek(parser, 0) == '>')) {
      parser->cursor += byte == '?';
      HtmlToken token = data_token(parser, HTML_TOKEN_PROCESSING_INSTRUCTION);
      token.name = name;
      return token;
    }
    html_append_byte(parser, byte);
  }
  parser->buffer_length = 0;
  return (HtmlToken){.type = HTML_TOKEN_EOF};
}

/* Unlike attribute values, DOCTYPE identifiers have no character references
   and even a quoted identifier ends abruptly at a greater-than sign. */
static const char *doctype_identifier(HtmlParser *parser) {
  skip_spaces(parser);
  int quote = peek(parser, 0);
  if (quote != '\'' && quote != '"') {
    return NULL;
  }
  parser->cursor++;
  int byte;
  while ((byte = peek(parser, 0)) >= 0 && byte != '>') {
    parser->cursor++;
    if (byte == quote) {
      break;
    }
    append_character(parser, byte);
  }
  return finish_buffer(parser);
}

static HtmlToken doctype(HtmlParser *parser) {
  skip_spaces(parser);
  int byte;
  while ((byte = peek(parser, 0)) >= 0 && !html_space(byte) && byte != '>') {
    parser->cursor++;
    append_character(parser, html_ascii_lower(byte));
  }
  HtmlToken token = {.type = HTML_TOKEN_DOCTYPE, .name = finish_buffer(parser)};
  skip_spaces(parser);
  if (prefix(parser, 0, "public", 1)) {
    parser->cursor += 6;
    token.public_id = doctype_identifier(parser);
    if (token.public_id) {
      token.system_id = doctype_identifier(parser);
    }
  } else if (prefix(parser, 0, "system", 1)) {
    parser->cursor += 6;
    token.system_id = doctype_identifier(parser);
  }
  /* In the bogus DOCTYPE state even stray quotes are discarded. */
  while ((byte = peek(parser, 0)) >= 0) {
    parser->cursor++;
    if (byte == '>') {
      break;
    }
  }
  return token;
}

static HtmlToken markup(HtmlParser *parser) {
  parser->cursor++;
  int byte = peek(parser, 0);
  if (alpha(byte)) {
    return tag(parser, HTML_TOKEN_START);
  }
  if (byte == '/') {
    parser->cursor++;
    if (alpha(peek(parser, 0))) {
      return tag(parser, HTML_TOKEN_END);
    }
    return comment(parser, 1);
  }
  if (byte == '?') {
    return instruction(parser);
  }
  if (byte == '!') {
    parser->cursor++;
    if (prefix(parser, 0, "--", 0)) {
      parser->cursor += 2;
      return comment(parser, 0);
    }
    if (parser->foreign && prefix(parser, 0, "[CDATA[", 0)) {
      parser->cursor += 7;
      while (parser->cursor < parser->length && !prefix(parser, 0, "]]>", 0)) {
        append_character(parser, (unsigned char)parser->input[parser->cursor++]);
      }
      if (parser->cursor < parser->length) {
        parser->cursor += 3;
      }
      return data_token(parser, HTML_TOKEN_TEXT);
    }
    if (prefix(parser, 0, "doctype", 1)) {
      parser->cursor += 7;
      return doctype(parser);
    }
  }
  return comment(parser, 1);
}

static int text_end(const HtmlParser *parser) {
  if (peek(parser, 0) != '<' || peek(parser, 1) != '/' ||
      !prefix(parser, 2, parser->text_element, 1)) {
    return 0;
  }
  int delimiter = peek(parser, 2 + strlen(parser->text_element));
  return delimiter >= 0 && name_end(delimiter);
}

typedef enum {
  SCRIPT_DATA,
  SCRIPT_LESS_THAN,
  SCRIPT_ESCAPE_START,
  SCRIPT_ESCAPE_START_DASH,
  SCRIPT_ESCAPED,
  SCRIPT_ESCAPED_DASH,
  SCRIPT_ESCAPED_DASH_DASH,
  SCRIPT_ESCAPED_LESS_THAN,
  SCRIPT_DOUBLE_ESCAPE_START,
  SCRIPT_DOUBLE_ESCAPED,
  SCRIPT_DOUBLE_ESCAPED_DASH,
  SCRIPT_DOUBLE_ESCAPED_DASH_DASH,
  SCRIPT_DOUBLE_ESCAPED_LESS_THAN,
  SCRIPT_DOUBLE_ESCAPE_END
} HtmlScriptState;

/* Script text is one character-token batch, ending only at an appropriate end
 * tag or EOF. The escape state therefore stays local to this scan. A literal
 * <script in escaped text suppresses end tags until its double escape ends. */
static HtmlToken script_text(HtmlParser *parser) {
  HtmlScriptState state = SCRIPT_DATA;
  char word[6];
  size_t word_length = 0;
  int byte;
  while ((byte = peek(parser, 0)) >= 0) {
    int can_end = state == SCRIPT_DATA || state == SCRIPT_ESCAPED ||
                  state == SCRIPT_ESCAPED_DASH || state == SCRIPT_ESCAPED_DASH_DASH;
    if (can_end && byte == '<' && text_end(parser)) {
      if (parser->buffer_length) {
        return data_token(parser, HTML_TOKEN_TEXT);
      }
      parser->text_element = NULL;
      return markup(parser);
    }
    switch (state) {
    case SCRIPT_DATA:
      if (byte == '<') {
        state = SCRIPT_LESS_THAN;
      }
      break;
    case SCRIPT_LESS_THAN:
      if (byte == '!') {
        state = SCRIPT_ESCAPE_START;
      } else {
        state = SCRIPT_DATA;
        continue;
      }
      break;
    case SCRIPT_ESCAPE_START:
      if (byte == '-') {
        state = SCRIPT_ESCAPE_START_DASH;
      } else {
        state = SCRIPT_DATA;
        continue;
      }
      break;
    case SCRIPT_ESCAPE_START_DASH:
      if (byte == '-') {
        state = SCRIPT_ESCAPED_DASH_DASH;
      } else {
        state = SCRIPT_DATA;
        continue;
      }
      break;
    case SCRIPT_ESCAPED:
    case SCRIPT_ESCAPED_DASH:
    case SCRIPT_ESCAPED_DASH_DASH:
      if (byte == '-') {
        state =
            state == SCRIPT_ESCAPED ? SCRIPT_ESCAPED_DASH : SCRIPT_ESCAPED_DASH_DASH;
      } else if (byte == '<') {
        state = SCRIPT_ESCAPED_LESS_THAN;
      } else if (byte == '>' && state == SCRIPT_ESCAPED_DASH_DASH) {
        state = SCRIPT_DATA;
      } else {
        state = SCRIPT_ESCAPED;
      }
      break;
    case SCRIPT_ESCAPED_LESS_THAN:
      word_length = 0;
      state = alpha(byte) ? SCRIPT_DOUBLE_ESCAPE_START : SCRIPT_ESCAPED;
      continue;
    case SCRIPT_DOUBLE_ESCAPE_START:
    case SCRIPT_DOUBLE_ESCAPE_END: {
      int entering = state == SCRIPT_DOUBLE_ESCAPE_START;
      if (alpha(byte)) {
        if (word_length < sizeof word) {
          word[word_length++] = (char)html_ascii_lower(byte);
        } else {
          word_length = sizeof word + 1;
        }
      } else if (html_space(byte) || byte == '/' || byte == '>') {
        int matches =
            word_length == sizeof word && !memcmp(word, "script", sizeof word);
        if (entering) {
          state = matches ? SCRIPT_DOUBLE_ESCAPED : SCRIPT_ESCAPED;
        } else {
          state = matches ? SCRIPT_ESCAPED : SCRIPT_DOUBLE_ESCAPED;
        }
      } else {
        state = entering ? SCRIPT_ESCAPED : SCRIPT_DOUBLE_ESCAPED;
        continue;
      }
      break;
    }
    case SCRIPT_DOUBLE_ESCAPED:
    case SCRIPT_DOUBLE_ESCAPED_DASH:
    case SCRIPT_DOUBLE_ESCAPED_DASH_DASH:
      if (byte == '-') {
        state = state == SCRIPT_DOUBLE_ESCAPED ? SCRIPT_DOUBLE_ESCAPED_DASH
                                               : SCRIPT_DOUBLE_ESCAPED_DASH_DASH;
      } else if (byte == '<') {
        state = SCRIPT_DOUBLE_ESCAPED_LESS_THAN;
      } else if (byte == '>' && state == SCRIPT_DOUBLE_ESCAPED_DASH_DASH) {
        state = SCRIPT_DATA;
      } else {
        state = SCRIPT_DOUBLE_ESCAPED;
      }
      break;
    case SCRIPT_DOUBLE_ESCAPED_LESS_THAN:
      if (byte == '/') {
        word_length = 0;
        state = SCRIPT_DOUBLE_ESCAPE_END;
      } else {
        state = SCRIPT_DOUBLE_ESCAPED;
        continue;
      }
      break;
    }
    parser->cursor++;
    append_character(parser, byte);
  }
  return parser->buffer_length ? data_token(parser, HTML_TOKEN_TEXT)
                               : (HtmlToken){.type = HTML_TOKEN_EOF};
}

HtmlToken html_next_token(HtmlParser *parser) {
  if (parser->text_element && !parser->text_fragment &&
      !strcmp(parser->text_element, "script")) {
    return script_text(parser);
  }
  int byte;
  while ((byte = peek(parser, 0)) >= 0) {
    if (parser->text_element) {
      if (!parser->text_fragment && text_end(parser)) {
        if (parser->buffer_length) {
          break;
        }
        parser->text_element = NULL;
        return markup(parser);
      }
    } else if (byte == '<') {
      int following = peek(parser, 1);
      int after_slash = following == '/' ? peek(parser, 2) : -1;
      if (after_slash == '>') {
        parser->cursor += 3;
        continue;
      }
      if (alpha(following) || following == '!' || following == '?' ||
          after_slash >= 0) {
        if (parser->buffer_length) {
          break;
        }
        return markup(parser);
      }
    }
    parser->cursor++;
    if (byte == '&' && (!parser->text_element || parser->text_references)) {
      html_read_reference(parser, 0);
    } else if (byte || parser->text_element || parser->foreign) {
      append_character(parser, byte);
    }
  }
  if (parser->buffer_length) {
    return data_token(parser, HTML_TOKEN_TEXT);
  }
  return (HtmlToken){.type = HTML_TOKEN_EOF};
}
