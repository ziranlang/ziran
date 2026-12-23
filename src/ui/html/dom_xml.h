/* XML input is case-sensitive and keeps namespace bindings. Convert it into
 * ordinary live DOM nodes so mutation, reachability and browsing contexts use
 * the same ownership model as HTML. Only in-memory input is parsed. */
#include <libxml/parser.h>
#include <libxml/parserInternals.h>
#include <libxml/tree.h>
#include <libxml/xpath.h>
#include <limits.h>

static int xml_mime(const char *type) {
  return token_in("application/xml text/xml image/svg+xml application/xhtml+xml", type);
}

static const char *dom_namespace(Node *node) {
  if (node->xml) {
    return node->uri;
  }
  return node->html.ns == HTML_NS_SVG    ? "http://www.w3.org/2000/svg"
         : node->html.ns == HTML_NS_MATH ? "http://www.w3.org/1998/Math/MathML"
                                         : "http://www.w3.org/1999/xhtml";
}

static char *xml_qualified(const xmlChar *prefix, const xmlChar *name) {
  size_t length = xmlStrlen(name) + (prefix ? xmlStrlen(prefix) + 1 : 0);
  char *key = malloc(length + 1);
  if (!key) {
    zx_error("out of memory");
  }
  if (prefix) {
    snprintf(key, length + 1, "%s:%s", (const char *)prefix, (const char *)name);
  } else {
    memcpy(key, name, length + 1);
  }
  return key;
}

static void xml_import_children(ZxRuntime *r, Node *owner, xmlNode *source) {
  for (xmlNode *n = source; n; n = n->next) {
    Node *node;
    if (n->type == XML_ELEMENT_NODE) {
      node = allocate_node(r, HTML_ELEMENT);
      node->xml = 1;
      node->name = strdup((const char *)n->name);
      node->html.name = node->name;
      if (n->ns) {
        node->uri = strdup((const char *)n->ns->href);
        if (n->ns->prefix) {
          node->prefix = strdup((const char *)n->ns->prefix);
        }
        if (!strcmp(node->uri, "http://www.w3.org/2000/svg")) {
          node->html.ns = HTML_NS_SVG;
        } else if (!strcmp(node->uri, "http://www.w3.org/1998/Math/MathML")) {
          node->html.ns = HTML_NS_MATH;
        }
      }
      for (xmlNs *ns = n->nsDef; ns; ns = ns->next) {
        char *key =
            ns->prefix ? xml_qualified(BAD_CAST "xmlns", ns->prefix) : strdup("xmlns");
        int ok = update_attribute(node, key, (const char *)ns->href, 0);
        free(key);
        if (!ok) {
          zx_error("cannot store namespace declaration");
        }
      }
      for (xmlAttr *a = n->properties; a; a = a->next) {
        char *key = xml_qualified(a->ns ? a->ns->prefix : NULL, a->name);
        xmlChar *value = xmlNodeListGetString(n->doc, a->children, 1);
        int ok = update_attribute(node, key, value ? (const char *)value : "", 0);
        xmlFree(value);
        free(key);
        if (!ok) {
          zx_error("cannot store XML attribute");
        }
      }
      xml_import_children(r, node, n->children);
    } else if (n->type == XML_TEXT_NODE || n->type == XML_CDATA_SECTION_NODE ||
               n->type == XML_COMMENT_NODE || n->type == XML_PI_NODE) {
      node = allocate_node(r, n->type == XML_COMMENT_NODE ? HTML_COMMENT
                              : n->type == XML_PI_NODE    ? HTML_PROCESSING_INSTRUCTION
                                                          : HTML_TEXT);
      node->xml = 1;
      node->data = strdup(n->content ? (const char *)n->content : "");
      node->html.data = node->data;
      node->html.data_length = strlen(node->data);
      if (n->type == XML_PI_NODE) {
        node->name = strdup((const char *)n->name);
        node->html.name = node->name;
      }
    } else {
      continue;
    }
    append(r, owner, node);
  }
}

/* Keep the SAX resolver local to the parser. Never let an external identifier
 * in markup open a file or make a request, including nested parameter entities. */
static xmlEntity *local_entity(void *ctx, const xmlChar *name) {
  xmlEntity *e = xmlSAX2GetEntity(ctx, name);
  if (e && e->etype == XML_EXTERNAL_GENERAL_PARSED_ENTITY) {
    xmlStopParser(ctx);
    return NULL;
  }
  return e;
}

static xmlEntity *local_parameter(void *ctx, const xmlChar *name) {
  xmlEntity *e = xmlSAX2GetParameterEntity(ctx, name);
  if (e && e->etype == XML_EXTERNAL_PARAMETER_ENTITY) {
    xmlStopParser(ctx);
    return NULL;
  }
  return e;
}

static xmlDoc *read_xml_bytes(const char *bytes, size_t length, const char *mime) {
  if (length > INT_MAX) {
    return NULL;
  }
  xmlParserCtxt *ctx = xmlCreateMemoryParserCtxt(bytes, (int)length);
  if (!ctx) {
    return NULL;
  }
  xmlCtxtUseOptions(ctx, XML_PARSE_NONET | XML_PARSE_NOERROR | XML_PARSE_NOWARNING |
                             XML_PARSE_NOENT);
  ctx->sax->getEntity = local_entity;
  ctx->sax->getParameterEntity = local_parameter;
  int failed = 0;
  if (!strcmp(mime, "application/xml-dtd")) {
    ctx->myDoc = xmlNewDoc(BAD_CAST "1.0");
    ctx->inSubset = 2;
    xmlParseExternalSubset(ctx, NULL, NULL);
  } else if (!strcmp(mime, "application/xml-external-parsed-entity")) {
    /* libxml2 2.9's xmlParseExtParsedEnt starts with the document XMLDecl
     * production. Consume the optional TextDecl (encoding required) first. */
    if (length > 5 && !memcmp(bytes, "<?xml", 5) && strchr(" \t\r\n", bytes[5])) {
      xmlParseTextDecl(ctx);
    }
    failed = !ctx->wellFormed || xmlParseExtParsedEnt(ctx);
  } else {
    /* DOMParser accepts Unicode strings already decoded by the caller. */
    xmlSwitchEncoding(ctx, XML_CHAR_ENCODING_UTF8);
    failed = xmlParseDocument(ctx);
  }
  xmlDoc *source = ctx->myDoc;
  if (failed || !ctx->wellFormed || ctx->errNo == XML_ERR_USER_STOP) {
    xmlFreeDoc(source);
    source = NULL;
  }
  xmlFreeParserCtxt(ctx);
  return source;
}

static Node *parse_xml_document(ZxRuntime *r, const char *bytes, size_t length,
                                const char *mime) {
  Node *doc = allocate_node(r, HTML_DOCUMENT);
  doc->xml = 1;
  doc->mime = strdup(mime);
  xmlDoc *source = read_xml_bytes(bytes, length, mime);
  if (!source) {
    Node *error = allocate_node(r, HTML_ELEMENT);
    error->xml = 1;
    error->html.name = "parsererror";
    error->uri = strdup("http://www.mozilla.org/newlayout/xml/parsererror.xml");
    append(r, error, text_node(r, zx_utf8(r, "Unable to parse XML document")));
    append(r, doc, error);
    return doc;
  }
  xml_import_children(r, doc, source->children);
  xmlFreeDoc(source);
  return doc;
}

/* Build serialization and XPath input from current nodes, including edits
 * made since parsing. XPath on HTML omits implicit HTML namespace bindings. */
static xmlNode *project_xml(Node *node, xmlDoc *doc, xmlNode *owner, int xpath,
                            unsigned depth) {
  if (depth > 1024) {
    zx_error("XML nesting limit exceeded");
  }
  xmlNode *out;
  if (node->html.type == HTML_TEXT) {
    out = xmlNewDocTextLen(doc, BAD_CAST node->html.data, (int)node->html.data_length);
  } else if (node->html.type == HTML_COMMENT) {
    out = xmlNewDocComment(doc, BAD_CAST node->html.data);
  } else if (node->html.type == HTML_PROCESSING_INSTRUCTION) {
    out = xmlNewDocPI(doc, BAD_CAST node->html.name, BAD_CAST node->html.data);
  } else if (node->html.type == HTML_ELEMENT) {
    out = xmlNewDocNode(doc, NULL, BAD_CAST node->html.name, NULL);
  } else {
    return NULL;
  }
  if (!out) {
    zx_error("cannot allocate XML node");
  }
  if (owner) {
    out = xmlAddChild(owner, out);
  } else {
    xmlDocSetRootElement(doc, out);
  }
  if (node->html.type == HTML_ELEMENT) {
    for (const HtmlAttribute *attr = node->html.attributes; attr; attr = attr->next) {
      if (!strcmp(attr->name, "xmlns") || !strncmp(attr->name, "xmlns:", 6)) {
        xmlNewNs(out, BAD_CAST attr->value,
                 attr->name[5] ? BAD_CAST(attr->name + 6) : NULL);
      } else {
        xmlNewProp(out, BAD_CAST attr->name, BAD_CAST attr->value);
      }
    }
    const char *uri = xpath && !node->xml ? NULL : dom_namespace(node);
    if (uri && *uri) {
      xmlNs *ns = xmlSearchNs(doc, out, BAD_CAST node->prefix);
      if (!ns || !xmlStrEqual(ns->href, BAD_CAST uri)) {
        ns = xmlNewNs(out, BAD_CAST uri, BAD_CAST node->prefix);
      }
      xmlSetNs(out, ns);
    }
    for (Node *child = first(node); child; child = next(child)) {
      project_xml(child, doc, out, xpath, depth + 1);
    }
  }
  return out;
}

static ZxValue serialize_xml(ZxRuntime *r, Node *node, int children) {
  xmlDoc *doc = xmlNewDoc(BAD_CAST "1.0");
  xmlBuffer *buffer = xmlBufferCreate();
  if (!doc || !buffer) {
    zx_error("cannot allocate XML serializer");
  }
  if (children || node->html.type == HTML_DOCUMENT ||
      node->html.type == HTML_DOCUMENT_FRAGMENT) {
    xmlNode *root = xmlNewDocNode(doc, NULL, BAD_CAST "fragment", NULL);
    xmlDocSetRootElement(doc, root);
    if (children && node->uri) {
      xmlNewNs(root, BAD_CAST node->uri, BAD_CAST node->prefix);
    }
    for (Node *child = first(node); child; child = next(child)) {
      project_xml(child, doc, root, 0, 0);
    }
    for (xmlNode *child = root->children; child; child = child->next) {
      xmlNodeDump(buffer, doc, child, 0, 0);
    }
  } else {
    xmlNode *root = project_xml(node, doc, NULL, 0, 0);
    if (root) {
      xmlNodeDump(buffer, doc, root, 0, 0);
    }
  }
  ZxValue result =
      zx_utf8_bytes(r, (const char *)xmlBufferContent(buffer), xmlBufferLength(buffer));
  xmlBufferFree(buffer);
  xmlFreeDoc(doc);
  return result;
}

static Node *xml_fragment(ZxRuntime *r, Node *context, ZxValue markup) {
  size_t length;
  char *input = zx_to_utf8_bytes(r, markup, &length);
  xmlDoc *doc = xmlNewDoc(BAD_CAST "1.0");
  xmlNode *root = xmlNewDocNode(doc, NULL, BAD_CAST "fragment", NULL);
  xmlDocSetRootElement(doc, root);
  for (Node *node = context; node; node = parent(node)) {
    for (const HtmlAttribute *a = node->html.attributes; a; a = a->next) {
      if (!strcmp(a->name, "xmlns") || !strncmp(a->name, "xmlns:", 6)) {
        const xmlChar *prefix = a->name[5] ? BAD_CAST(a->name + 6) : NULL;
        if (!xmlSearchNs(doc, root, prefix)) {
          xmlNewNs(root, BAD_CAST a->value, prefix);
        }
      }
    }
  }
  xmlNode *list = NULL;
  int status = length > INT_MAX
                   ? XML_ERR_INTERNAL_ERROR
                   : xmlParseInNodeContext(root, input, (int)length,
                                           XML_PARSE_NONET | XML_PARSE_NOERROR |
                                               XML_PARSE_NOWARNING,
                                           &list);
  free(input);
  Node *fragment = allocate_node(r, HTML_DOCUMENT_FRAGMENT);
  if (!status) {
    xml_import_children(r, fragment, list);
  }
  xmlFreeNodeList(list);
  xmlFreeDoc(doc);
  if (status) {
    dom_exception(r, "SyntaxError", "malformed XML fragment");
  }
  return fragment;
}

static ZxValue xml_serialize_call(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                                  size_t count) {
  (void)fn;
  if (!count) {
    dom_exception(r, "TypeError", "expected a node");
  }
  return serialize_xml(r, unwrap(args[0]), 0);
}

static ZxValue xml_serializer(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                              size_t count) {
  (void)fn;
  (void)args;
  (void)count;
  ZxValue object = zx_object(r, NULL, NULL, 0);
  put(r, object, "serializeToString",
      zx_native_closure(r, xml_serialize_call, NULL, 0));
  return object;
}

static ZxValue xpath_evaluate(ZxRuntime *r, const ZxValue *args, size_t count) {
  if (count < 2 || args[0].type != ZX_STRING ||
      (count > 2 && args[2].type != ZX_NULL && args[2].type != ZX_VOID)) {
    dom_exception(r, "TypeError",
                  "expected XPath and context without a namespace resolver");
  }
  Node *context = unwrap(args[1]);
  int document = context->html.type == HTML_DOCUMENT;
  Node *root = context;
  if (document) {
    root = first(context);
    while (root && root->html.type != HTML_ELEMENT) {
      root = next(root);
    }
  }
  if (!root || root->html.type != HTML_ELEMENT) {
    dom_exception(r, "NotSupportedError", "XPath requires an element or document");
  }
  xmlDoc *doc = xmlNewDoc(BAD_CAST "1.0");
  xmlNode *target = project_xml(root, doc, NULL, 1, 0);
  xmlXPathContext *scope = xmlXPathNewContext(doc);
  scope->node = document ? (xmlNode *)doc : target;
  char *expression = zx_to_utf8(r, args[0]);
  xmlXPathObject *value = xmlXPathEvalExpression(BAD_CAST expression, scope);
  free(expression);
  ZxValue result = zx_object(r, NULL, NULL, 0);
  int type = count > 3 && args[3].type == ZX_NUMBER ? (int)args[3].number : 0;
  if (value && !type) {
    type = value->type == XPATH_NUMBER    ? 1
           : value->type == XPATH_STRING  ? 2
           : value->type == XPATH_BOOLEAN ? 3
                                          : 0;
  }
  if (value && type == 1) {
    put(r, result, "numberValue", zx_number(xmlXPathCastToNumber(value)));
  } else if (value && type == 2) {
    xmlChar *text = xmlXPathCastToString(value);
    put(r, result, "stringValue", zx_utf8(r, (const char *)text));
    xmlFree(text);
  } else if (value && type == 3) {
    put(r, result, "booleanValue", zx_boolean(xmlXPathCastToBoolean(value)));
  }
  int valid = value != NULL;
  xmlXPathFreeObject(value);
  xmlXPathFreeContext(scope);
  xmlFreeDoc(doc);
  if (!valid || type < 1 || type > 3) {
    dom_exception(r, valid ? "NotSupportedError" : "SyntaxError",
                  valid ? "expected a scalar XPath result" : "invalid XPath");
  }
  put(r, result, "resultType", zx_number(type));
  return result;
}

static void xml_globals(ZxRuntime *r, ZxValue fields) {
  put(r, fields, "XMLSerializer", zx_native_closure(r, xml_serializer, NULL, 0));
  ZxValue types = zx_object(r, NULL, NULL, 0);
  put(r, types, "ANY_TYPE", zx_number(0));
  put(r, types, "NUMBER_TYPE", zx_number(1));
  put(r, types, "STRING_TYPE", zx_number(2));
  put(r, types, "BOOLEAN_TYPE", zx_number(3));
  put(r, fields, "XPathResult", types);
}
