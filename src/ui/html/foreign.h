/* HTML tree construction, sections 13.2.6.1 and 13.2.6.5. The HTML tokenizer
   folds names before the tree builder can determine the element namespace. */
static const char *adjust_case(const char *name, const char *const *spellings) {
  for (size_t i = 0; spellings[i]; i++) {
    if (html_ascii_equal(name, spellings[i])) {
      return spellings[i];
    }
  }
  return name;
}

static void foreign_element(HtmlTree *tree, HtmlToken token, HtmlTreeNode *parent,
                            HtmlTreeNode *before, HtmlNamespace ns) {
  static const char *const tags[] = {"altGlyph",
                                     "altGlyphDef",
                                     "altGlyphItem",
                                     "animateColor",
                                     "animateMotion",
                                     "animateTransform",
                                     "clipPath",
                                     "feBlend",
                                     "feColorMatrix",
                                     "feComponentTransfer",
                                     "feComposite",
                                     "feConvolveMatrix",
                                     "feDiffuseLighting",
                                     "feDisplacementMap",
                                     "feDistantLight",
                                     "feDropShadow",
                                     "feFlood",
                                     "feFuncA",
                                     "feFuncB",
                                     "feFuncG",
                                     "feFuncR",
                                     "feGaussianBlur",
                                     "feImage",
                                     "feMerge",
                                     "feMergeNode",
                                     "feMorphology",
                                     "feOffset",
                                     "fePointLight",
                                     "feSpecularLighting",
                                     "feSpotLight",
                                     "feTile",
                                     "feTurbulence",
                                     "foreignObject",
                                     "glyphRef",
                                     "linearGradient",
                                     "radialGradient",
                                     "textPath",
                                     NULL};
  static const char *const attributes[] = {"attributeName",
                                           "attributeType",
                                           "baseFrequency",
                                           "baseProfile",
                                           "calcMode",
                                           "clipPathUnits",
                                           "diffuseConstant",
                                           "edgeMode",
                                           "filterUnits",
                                           "glyphRef",
                                           "gradientTransform",
                                           "gradientUnits",
                                           "kernelMatrix",
                                           "kernelUnitLength",
                                           "keyPoints",
                                           "keySplines",
                                           "keyTimes",
                                           "lengthAdjust",
                                           "limitingConeAngle",
                                           "markerHeight",
                                           "markerUnits",
                                           "markerWidth",
                                           "maskContentUnits",
                                           "maskUnits",
                                           "numOctaves",
                                           "pathLength",
                                           "patternContentUnits",
                                           "patternTransform",
                                           "patternUnits",
                                           "pointsAtX",
                                           "pointsAtY",
                                           "pointsAtZ",
                                           "preserveAlpha",
                                           "preserveAspectRatio",
                                           "primitiveUnits",
                                           "refX",
                                           "refY",
                                           "repeatCount",
                                           "repeatDur",
                                           "requiredExtensions",
                                           "requiredFeatures",
                                           "specularConstant",
                                           "specularExponent",
                                           "spreadMethod",
                                           "startOffset",
                                           "stdDeviation",
                                           "stitchTiles",
                                           "surfaceScale",
                                           "systemLanguage",
                                           "tableValues",
                                           "targetX",
                                           "targetY",
                                           "textLength",
                                           "viewBox",
                                           "viewTarget",
                                           "xChannelSelector",
                                           "yChannelSelector",
                                           "zoomAndPan",
                                           NULL};
  if (ns == HTML_NS_SVG) {
    token.name = adjust_case(token.name, tags);
  }
  for (HtmlAttribute *attr = token.attributes; attr;
       attr = (HtmlAttribute *)attr->next) {
    if (ns == HTML_NS_SVG) {
      attr->name = adjust_case(attr->name, attributes);
    } else if (!strcmp(attr->name, "definitionurl")) {
      attr->name = "definitionURL";
    }
  }
  HtmlTreeNode *node = insert_element(tree, token, parent, before, !token.self_closing);
  node->node.ns = ns;
}

static const HtmlNode *adjusted_current(HtmlTree *tree) {
  return tree->context && tree->open == tree->html ? tree->context : &tree->open->node;
}

static int integration_point(const HtmlNode *node) {
  if (node->ns == HTML_NS_SVG) {
    return ONE_OF(node->name, "foreignObject", "desc", "title");
  }
  if (node->ns == HTML_NS_MATH && !strcmp(node->name, "annotation-xml")) {
    const char *encoding = html_element_attribute(node, "encoding");
    return encoding && (html_ascii_equal(encoding, "text/html") ||
                        html_ascii_equal(encoding, "application/xhtml+xml"));
  }
  return 0;
}

static int math_text(const HtmlNode *node) {
  return node->ns == HTML_NS_MATH &&
         ONE_OF(node->name, "mi", "mo", "mn", "ms", "mtext");
}

static int foreign_token(HtmlTree *tree, HtmlToken token) {
  const HtmlNode *current = adjusted_current(tree);
  if (token.type == HTML_TOKEN_END && (current->ns || tree->open->inside_foreign)) {
    /* An end tag may also close HTML descendants of an integration point. */
    for (HtmlTreeNode *node = tree->open; node && node != tree->html;
         node = node->open_parent) {
      if (node->node.name && html_ascii_equal(node->node.name, token.name)) {
        if (!node->node.ns) {
          break;
        }
        close_through(tree, node);
        return 1;
      }
    }
  }
  if (!current->ns ||
      (token.type != HTML_TOKEN_TEXT && token.type != HTML_TOKEN_START &&
       token.type != HTML_TOKEN_END)) {
    return 0;
  }
  if (token.type != HTML_TOKEN_END &&
      (integration_point(current) ||
       (math_text(current) && !ONE_OF(token.name, "mglyph", "malignmark")) ||
       (current->ns == HTML_NS_MATH && !strcmp(current->name, "annotation-xml") &&
        token_is(token, HTML_TOKEN_START, "svg")))) {
    return 0;
  }
  if (token.type == HTML_TOKEN_TEXT) {
    append_text(tree, token.data, token.data_length, tree->open, NULL);
    return 1;
  }
  int font = 0;
  if (token_is(token, HTML_TOKEN_START, "font")) {
    for (const HtmlAttribute *a = token.attributes; a; a = a->next) {
      if (ONE_OF(a->name, "color", "face", "size")) {
        font = 1;
      }
    }
  }
  if (font || ONE_OF(token.name, "br", "p") ||
      (token.type == HTML_TOKEN_START &&
       ONE_OF(token.name, "b", "big", "blockquote", "body", "center", "code", "dd",
              "div", "dl", "dt", "em", "embed", "h1", "h2", "h3", "h4", "h5", "h6",
              "head", "hr", "i", "img", "li", "listing", "menu", "meta", "nobr", "ol",
              "pre", "ruby", "s", "small", "span", "strong", "strike", "sub", "sup",
              "table", "tt", "u", "ul", "var"))) {
    while (tree->open != tree->html && tree->open->node.ns &&
           !integration_point(&tree->open->node) && !math_text(&tree->open->node)) {
      tree->open = tree->open->open_parent;
    }
    return 0;
  }
  if (token.type == HTML_TOKEN_END) {
    return 0;
  }
  foreign_element(tree, token, tree->open, NULL, current->ns);
  return 1;
}
