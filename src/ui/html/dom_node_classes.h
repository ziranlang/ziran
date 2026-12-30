/* The classes of a page's nodes: each with its parent, the tags of its elements and the
 * methods that its prototype adds. A window makes one when a script or a node first
 * needs it. */
#define HTML_CONTENT_METHODS                                                           \
  "setHTML setHTMLUnsafe appendHTML appendHTMLUnsafe prependHTML prependHTMLUnsafe "   \
  "streamHTML streamHTMLUnsafe streamAppendHTML streamAppendHTMLUnsafe "               \
  "streamPrependHTML streamPrependHTMLUnsafe"
#define HTML_SIBLING_METHODS                                                           \
  "beforeHTML beforeHTMLUnsafe afterHTML afterHTMLUnsafe replaceWithHTML "             \
  "replaceWithHTMLUnsafe streamBeforeHTML streamBeforeHTMLUnsafe streamAfterHTML "     \
  "streamAfterHTMLUnsafe streamReplaceWithHTML streamReplaceWithHTMLUnsafe"

static const struct {
  const char *name, *parent, *tags, *methods;
} node_classes[] = {
    {"Node", "EventTarget", "",
     "appendChild cloneNode compareDocumentPosition contains getRootNode hasChildNodes "
     "insertBefore isDefaultNamespace isEqualNode isSameNode lookupNamespaceURI "
     "lookupPrefix normalize removeChild replaceChild"},
    {"Element", "Node", "",
     "after append attachShadow before checkVisibility closest getAttribute "
     "getAttributeNS getAttributeNames getAttributeNode getAttributeNodeNS "
     "getBoundingClientRect getClientRects getElementsByClassName "
     "getElementsByTagName getElementsByTagNameNS getHTML hasAttribute "
     "hasAttributeNS hasAttributes hasPointerCapture insertAdjacentElement "
     "insertAdjacentHTML insertAdjacentText matches moveBefore prepend querySelector "
     "querySelectorAll releasePointerCapture remove removeAttribute "
     "removeAttributeNS removeAttributeNode replaceChildren replaceWith "
     "requestFullscreen scroll scrollBy scrollIntoView scrollIntoViewIfNeeded "
     "scrollTo setAttribute setAttributeNS setAttributeNode "
     "setAttributeNodeNS " HTML_CONTENT_METHODS " " HTML_SIBLING_METHODS
     " setPointerCapture toggleAttribute"},
    {"HTMLElement", "Element",
     "abbr acronym address article aside b basefont bdi bdo big center cite code dd "
     "dfn dt em figcaption figure footer header hgroup i kbd main mark nav nobr "
     "noembed "
     "noframes noscript plaintext rb rp rt rtc ruby s samp search section small strike "
     "strong sub summary sup tt u var wbr",
     "attachInternals blur click focus hidePopover showPopover togglePopover"},
    {"HTMLUnknownElement", "HTMLElement", "", ""},
    {"HTMLAnchorElement", "HTMLElement", "a", "toString"},
    {"HTMLAreaElement", "HTMLElement", "area", "toString"},
    {"HTMLMediaElement", "HTMLElement", "",
     "addTextTrack canPlayType fastSeek getStartDate load play pause"},
    {"HTMLAudioElement", "HTMLMediaElement", "audio", ""},
    {"HTMLVideoElement", "HTMLMediaElement", "video",
     "requestPictureInPicture requestVideoFrameCallback cancelVideoFrameCallback "
     "getVideoPlaybackQuality"},
    {"HTMLBaseElement", "HTMLElement", "base", ""},
    {"HTMLBodyElement", "HTMLElement", "body", ""},
    {"HTMLBRElement", "HTMLElement", "br", ""},
    {"HTMLButtonElement", "HTMLElement", "button",
     "checkValidity reportValidity setCustomValidity"},
    {"HTMLCanvasElement", "HTMLElement", "canvas",
     "getContext toDataURL captureStream"},
    {"HTMLDataElement", "HTMLElement", "data", ""},
    {"HTMLDataListElement", "HTMLElement", "datalist", ""},
    {"HTMLDetailsElement", "HTMLElement", "details", ""},
    {"HTMLDialogElement", "HTMLElement", "dialog", "close requestClose show showModal"},
    {"HTMLDirectoryElement", "HTMLElement", "dir", ""},
    {"HTMLDivElement", "HTMLElement", "div", ""},
    {"HTMLDListElement", "HTMLElement", "dl", ""},
    {"HTMLEmbedElement", "HTMLElement", "embed", "getSVGDocument"},
    {"HTMLFieldSetElement", "HTMLElement", "fieldset",
     "checkValidity reportValidity setCustomValidity"},
    {"HTMLFontElement", "HTMLElement", "font", ""},
    {"HTMLFormElement", "HTMLElement", "form",
     "checkValidity reportValidity requestSubmit reset submit"},
    {"HTMLFrameElement", "HTMLElement", "frame", ""},
    {"HTMLFrameSetElement", "HTMLElement", "frameset", ""},
    {"HTMLHeadElement", "HTMLElement", "head", ""},
    {"HTMLHeadingElement", "HTMLElement", "h1 h2 h3 h4 h5 h6", ""},
    {"HTMLHRElement", "HTMLElement", "hr", ""},
    {"HTMLHtmlElement", "HTMLElement", "html", ""},
    {"HTMLIFrameElement", "HTMLElement", "iframe", "getSVGDocument"},
    {"HTMLImageElement", "HTMLElement", "img", "decode"},
    {"HTMLInputElement", "HTMLElement", "input",
     "checkValidity reportValidity select setCustomValidity setRangeText "
     "setSelectionRange stepDown "
     "stepUp showPicker"},
    {"HTMLLabelElement", "HTMLElement", "label", ""},
    {"HTMLLegendElement", "HTMLElement", "legend", ""},
    {"HTMLLIElement", "HTMLElement", "li", ""},
    {"HTMLLinkElement", "HTMLElement", "link", ""},
    {"HTMLMapElement", "HTMLElement", "map", ""},
    {"HTMLMarqueeElement", "HTMLElement", "marquee", "start stop"},
    {"HTMLMenuElement", "HTMLElement", "menu", ""},
    {"HTMLMetaElement", "HTMLElement", "meta", ""},
    {"HTMLMeterElement", "HTMLElement", "meter", ""},
    {"HTMLModElement", "HTMLElement", "del ins", ""},
    {"HTMLObjectElement", "HTMLElement", "object",
     "checkValidity getSVGDocument reportValidity setCustomValidity"},
    {"HTMLOListElement", "HTMLElement", "ol", ""},
    {"HTMLOptGroupElement", "HTMLElement", "optgroup", ""},
    {"HTMLOptionElement", "HTMLElement", "option", ""},
    {"HTMLOutputElement", "HTMLElement", "output",
     "checkValidity reportValidity setCustomValidity"},
    {"HTMLParagraphElement", "HTMLElement", "p", ""},
    {"HTMLParamElement", "HTMLElement", "param", ""},
    {"HTMLPictureElement", "HTMLElement", "picture", ""},
    {"HTMLPreElement", "HTMLElement", "listing pre xmp", ""},
    {"HTMLProgressElement", "HTMLElement", "progress", ""},
    {"HTMLQuoteElement", "HTMLElement", "blockquote q", ""},
    {"HTMLScriptElement", "HTMLElement", "script", ""},
    {"HTMLSelectElement", "HTMLElement", "select",
     "add checkValidity reportValidity item namedItem setCustomValidity showPicker"},
    {"HTMLSelectedContentElement", "HTMLElement", "selectedcontent", ""},
    {"HTMLSlotElement", "HTMLElement", "slot", "assign assignedElements assignedNodes"},
    {"HTMLSourceElement", "HTMLElement", "source", ""},
    {"HTMLSpanElement", "HTMLElement", "span", ""},
    {"HTMLStyleElement", "HTMLElement", "style", ""},
    {"HTMLTableCaptionElement", "HTMLElement", "caption", ""},
    {"HTMLTableCellElement", "HTMLElement", "td th", ""},
    {"HTMLTableColElement", "HTMLElement", "col colgroup", ""},
    {"HTMLTableElement", "HTMLElement", "table",
     "createCaption createTHead createTFoot createTBody deleteCaption deleteTHead "
     "deleteTFoot insertRow deleteRow"},
    {"HTMLTableRowElement", "HTMLElement", "tr", "insertCell deleteCell"},
    {"HTMLTableSectionElement", "HTMLElement", "tbody tfoot thead",
     "insertRow deleteRow"},
    {"HTMLTemplateElement", "HTMLElement", "template", ""},
    {"HTMLTextAreaElement", "HTMLElement", "textarea",
     "checkValidity reportValidity select setCustomValidity setRangeText "
     "setSelectionRange"},
    {"HTMLTimeElement", "HTMLElement", "time", ""},
    {"HTMLTitleElement", "HTMLElement", "title", ""},
    {"HTMLTrackElement", "HTMLElement", "track", ""},
    {"HTMLUListElement", "HTMLElement", "ul", ""},
    {"SVGElement", "Element", "", "blur focus"},
    {"SVGAElement", "SVGGraphicsElement", "a", ""},
    {"SVGAnimateElement", "SVGAnimationElement", "animate", ""},
    {"SVGAnimateMotionElement", "SVGAnimationElement", "animateMotion", ""},
    {"SVGAnimateTransformElement", "SVGAnimationElement", "animateTransform", ""},
    {"SVGAnimationElement", "SVGElement", "", ""},
    {"SVGCircleElement", "SVGGeometryElement", "circle", ""},
    {"SVGClipPathElement", "SVGElement", "clipPath", ""},
    {"SVGComponentTransferFunctionElement", "SVGElement", "", ""},
    {"SVGDefsElement", "SVGGraphicsElement", "defs", ""},
    {"SVGDescElement", "SVGElement", "desc", ""},
    {"SVGEllipseElement", "SVGGeometryElement", "ellipse", ""},
    {"SVGFEBlendElement", "SVGElement", "feBlend", ""},
    {"SVGFEColorMatrixElement", "SVGElement", "feColorMatrix", ""},
    {"SVGFEComponentTransferElement", "SVGElement", "feComponentTransfer", ""},
    {"SVGFECompositeElement", "SVGElement", "feComposite", ""},
    {"SVGFEConvolveMatrixElement", "SVGElement", "feConvolveMatrix", ""},
    {"SVGFEDiffuseLightingElement", "SVGElement", "feDiffuseLighting", ""},
    {"SVGFEDisplacementMapElement", "SVGElement", "feDisplacementMap", ""},
    {"SVGFEDistantLightElement", "SVGElement", "feDistantLight", ""},
    {"SVGFEDropShadowElement", "SVGElement", "feDropShadow", ""},
    {"SVGFEFloodElement", "SVGElement", "feFlood", ""},
    {"SVGFEFuncAElement", "SVGComponentTransferFunctionElement", "feFuncA", ""},
    {"SVGFEFuncBElement", "SVGComponentTransferFunctionElement", "feFuncB", ""},
    {"SVGFEFuncGElement", "SVGComponentTransferFunctionElement", "feFuncG", ""},
    {"SVGFEFuncRElement", "SVGComponentTransferFunctionElement", "feFuncR", ""},
    {"SVGFEGaussianBlurElement", "SVGElement", "feGaussianBlur", ""},
    {"SVGFEImageElement", "SVGElement", "feImage", ""},
    {"SVGFEMergeElement", "SVGElement", "feMerge", ""},
    {"SVGFEMergeNodeElement", "SVGElement", "feMergeNode", ""},
    {"SVGFEMorphologyElement", "SVGElement", "feMorphology", ""},
    {"SVGFEOffsetElement", "SVGElement", "feOffset", ""},
    {"SVGFEPointLightElement", "SVGElement", "fePointLight", ""},
    {"SVGFESpecularLightingElement", "SVGElement", "feSpecularLighting", ""},
    {"SVGFESpotLightElement", "SVGElement", "feSpotLight", ""},
    {"SVGFETileElement", "SVGElement", "feTile", ""},
    {"SVGFETurbulenceElement", "SVGElement", "feTurbulence", ""},
    {"SVGFilterElement", "SVGElement", "filter", ""},
    {"SVGForeignObjectElement", "SVGGraphicsElement", "foreignObject", ""},
    {"SVGGElement", "SVGGraphicsElement", "g", ""},
    {"SVGGeometryElement", "SVGGraphicsElement", "", ""},
    {"SVGGradientElement", "SVGElement", "", ""},
    {"SVGGraphicsElement", "SVGElement", "", ""},
    {"SVGImageElement", "SVGGraphicsElement", "image", ""},
    {"SVGLineElement", "SVGGeometryElement", "line", ""},
    {"SVGLinearGradientElement", "SVGGradientElement", "linearGradient", ""},
    {"SVGMPathElement", "SVGElement", "mpath", ""},
    {"SVGMarkerElement", "SVGElement", "marker", ""},
    {"SVGMaskElement", "SVGElement", "mask", ""},
    {"SVGMetadataElement", "SVGElement", "metadata", ""},
    {"SVGPathElement", "SVGGeometryElement", "path", ""},
    {"SVGPatternElement", "SVGElement", "pattern", ""},
    {"SVGPolygonElement", "SVGGeometryElement", "polygon", ""},
    {"SVGPolylineElement", "SVGGeometryElement", "polyline", ""},
    {"SVGRadialGradientElement", "SVGGradientElement", "radialGradient", ""},
    {"SVGRectElement", "SVGGeometryElement", "rect", ""},
    {"SVGSVGElement", "SVGGraphicsElement", "svg", ""},
    {"SVGScriptElement", "SVGElement", "script", ""},
    {"SVGSetElement", "SVGAnimationElement", "set", ""},
    {"SVGStopElement", "SVGElement", "stop", ""},
    {"SVGStyleElement", "SVGElement", "style", ""},
    {"SVGSwitchElement", "SVGGraphicsElement", "switch", ""},
    {"SVGSymbolElement", "SVGElement", "symbol", ""},
    {"SVGTSpanElement", "SVGTextPositioningElement", "tspan", ""},
    {"SVGTextContentElement", "SVGGraphicsElement", "", ""},
    {"SVGTextElement", "SVGTextPositioningElement", "text", ""},
    {"SVGTextPathElement", "SVGTextContentElement", "textPath", ""},
    {"SVGTextPositioningElement", "SVGTextContentElement", "", ""},
    {"SVGTitleElement", "SVGElement", "title", ""},
    {"SVGUseElement", "SVGGraphicsElement", "use", ""},
    {"SVGViewElement", "SVGElement", "view", ""},
    {"MathMLElement", "Element", "", "blur focus"},
    {"CharacterData", "Node", "",
     "after appendData before deleteData insertData remove replaceData replaceWith "
     "substringData " HTML_SIBLING_METHODS},
    {"Text", "CharacterData", "", "splitText"},
    {"CDATASection", "Text", "", ""},
    {"DOMImplementation", "", "", ""},
    {"Comment", "CharacterData", "", ""},
    {"ProcessingInstruction", "CharacterData", "", ""},
    {"DocumentType", "Node", "", "after before remove replaceWith"},
    {"Document", "Node", "",
     "adoptNode append captureEvents clear close createAttribute "
     "createAttributeNS createCDATASection createComment "
     "createDocumentFragment createElement createElementNS createEvent "
     "createNodeIterator createProcessingInstruction createRange getSelection "
     "caretPositionFromPoint caretRangeFromPoint "
     "createTextNode createTreeWalker elementFromPoint elementsFromPoint "
     "createExpression createNSResolver evaluate execCommand "
     "exitFullscreen exitPictureInPicture exitPointerLock getElementById "
     "getElementsByClassName "
     "getElementsByName "
     "getElementsByTagName getElementsByTagNameNS hasFocus hasStorageAccess importNode "
     "moveBefore open prepend queryCommandEnabled queryCommandIndeterm "
     "queryCommandState queryCommandSupported queryCommandValue querySelector "
     "querySelectorAll "
     "releaseEvents replaceChildren requestStorageAccess write writeln"},
    {"HTMLDocument", "Document", "", ""},
    {"XMLDocument", "Document", "", ""},
    {"DocumentFragment", "Node", "",
     "append getElementById moveBefore prepend querySelector querySelectorAll "
     "replaceChildren"},
    {"ShadowRoot", "DocumentFragment", "",
     "elementFromPoint elementsFromPoint getHTML " HTML_CONTENT_METHODS},
    {"MediaQueryList", "EventTarget", "", "addListener removeListener"},
    {"DOMPointReadOnly", "", "", ""},
    {"DOMPoint", "DOMPointReadOnly", "", ""},
    {"DOMMatrixReadOnly", "", "", ""},
    {"DOMMatrix", "DOMMatrixReadOnly", "", ""},
    {"DOMQuad", "", "", ""},
    {"SVGLength", "", "", ""},
    {"SVGAngle", "", "", ""},
    {"SVGPreserveAspectRatio", "", "", ""},
    {"SVGNumber", "", "", ""},
    {"SVGTransform", "", "", ""},
    {"SVGUnitTypes", "", "", ""},
    {"SVGPointList", "", "", ""},
    {"SVGTransformList", "", "", ""},
    {"SVGLengthList", "", "", ""},
    {"SVGNumberList", "", "", ""},
    {"SVGStringList", "", "", ""},
    {"SVGAnimatedLengthList", "", "", ""},
    {"SVGAnimatedNumberList", "", "", ""},
    {"SVGAnimatedTransformList", "", "", ""},
    {"SVGAnimatedRect", "", "", ""},
    {"SVGAnimatedNumber", "", "", ""},
    {"SVGAnimatedString", "", "", ""},
    {"SVGAnimatedBoolean", "", "", ""},
    {"SVGAnimatedInteger", "", "", ""},
    {"SVGAnimatedEnumeration", "", "", ""},
    {"SVGAnimatedLength", "", "", ""},
    {"SVGAnimatedAngle", "", "", ""},
    {"SVGAnimatedPreserveAspectRatio", "", "", ""},
    {"SVGPoint", "", "", ""},
    {"SVGMatrix", "", "", ""},
    {"SVGRect", "", "", ""},
    {"DOMRectReadOnly", "", "", ""},
    {"DOMRect", "DOMRectReadOnly", "", ""},
    {"NodeRange", "AbstractRange", "", ""},
    {"FragmentDirective", "", "", ""},
    {"CSSPositionTryDescriptors", "CSSStyleDeclaration", "", ""},
    /* This suffix is indexed from NODE_CLASSES - LIST_CLASSES. Only entries
     * from list_classes belong here, in exactly that order. */
    {"HTMLCollection", "", "", "item namedItem"},
    {"NodeList", "", "", "entries forEach item keys values"},
    {"RadioNodeList", "NodeList", "", ""},
    {"HTMLOptionsCollection", "HTMLCollection", "", "add remove"},
    {"HTMLFormControlsCollection", "HTMLCollection", "", "namedItem"},
    {"HTMLAllCollection", "", "", "item namedItem"},
    {"DOMTokenList", "", "",
     "add contains entries forEach item keys remove replace supports toString toggle "
     "values"},
    {"DOMStringList", "", "", "contains item"},
    {"DOMRectList", "", "", "item"},
    {"CSSRuleList", "", "", "item"},
    {"StyleSheetList", "", "", "item"},
    {"DOMStringMap", "", "", ""},
    {"NamedNodeMap", "", "",
     "getNamedItem getNamedItemNS item removeNamedItem removeNamedItemNS setNamedItem "
     "setNamedItemNS"},
    {"Attr", "Node", "", ""},
    {"TreeWalker", "", "",
     "firstChild lastChild nextNode nextSibling parentNode previousNode "
     "previousSibling"},
    {"NodeIterator", "", "", "detach nextNode previousNode"},
    {"AbstractRange", "", "", ""},
    {"StaticRange", "NodeRange", "", ""},
    {"Range", "NodeRange", "",
     "setStart setEnd setStartBefore setStartAfter setEndBefore setEndAfter "
     "getClientRects getBoundingClientRect selectNode selectNodeContents collapse "
     "cloneRange compareBoundaryPoints "
     "comparePoint "
     "isPointInRange intersectsNode toString detach createContextualFragment "
     "cloneContents "
     "deleteContents extractContents insertNode surroundContents"},
    {"Selection", "", "",
     "addRange removeRange getRangeAt removeAllRanges empty collapse setPosition "
     "collapseToStart collapseToEnd setBaseAndExtent extend modify selectAllChildren "
     "containsNode getComposedRanges "
     "deleteFromDocument toString"},
    {"CaretPosition", "", "", "getClientRect"},
    {"CSSStyleDeclaration", "", "",
     "getPropertyPriority getPropertyValue item removeProperty setProperty"},
    {"MediaList", "", "", "appendMedium deleteMedium item toString"},
    {"StyleSheet", "", "", ""},
    {"CSSStyleSheet", "StyleSheet", "",
     "addRule deleteRule insertRule removeRule replace replaceSync"},
    {"CSSRule", "", "", ""},
    {"CSSGroupingRule", "CSSRule", "", "deleteRule insertRule"},
    {"CSSConditionRule", "CSSGroupingRule", "", ""},
    {"CSSStyleRule", "CSSRule", "", "deleteRule insertRule"},
    {"CSSNestedDeclarations", "CSSRule", "", ""},
    {"CSSKeyframeRule", "CSSRule", "", ""},
    {"CSSMediaRule", "CSSConditionRule", "", ""},
    {"CSSSupportsRule", "CSSConditionRule", "", ""},
    {"CSSContainerRule", "CSSConditionRule", "", ""},
    {"CSSLayerBlockRule", "CSSGroupingRule", "", ""},
    {"CSSScopeRule", "CSSGroupingRule", "", ""},
    {"CSSStartingStyleRule", "CSSGroupingRule", "", ""},
    {"CSSLayerStatementRule", "CSSRule", "", ""},
    {"CSSImportRule", "CSSRule", "", ""},
    {"CSSNamespaceRule", "CSSRule", "", ""},
    {"CSSFontFaceRule", "CSSRule", "", ""},
    {"CSSPageRule", "CSSGroupingRule", "", ""},
    {"CSSKeyframesRule", "CSSRule", "", "appendRule deleteRule findRule"},
    {"CSSPropertyRule", "CSSRule", "", ""},
    {"CSSCounterStyleRule", "CSSRule", "", ""},
    {"CSSFontPaletteValuesRule", "CSSRule", "", ""},
    {"CSSViewTransitionRule", "CSSRule", "", ""},
    {"CSSPositionTryRule", "CSSRule", "", ""},
    {"CSSFontFeatureValuesRule", "CSSRule", "", ""}};

enum { NODE_CLASSES = sizeof node_classes / sizeof *node_classes };

/* The number of the class NAME, or -1. */
static int node_class_named(const char *name) {
  for (int i = 0; i < NODE_CLASSES; i++) {
    if (!strcmp(node_classes[i].name, name)) {
      return i;
    }
  }
  return -1;
}

static int element_class(Node *node) {
  const char *space = dom_namespace(node);
  int svg = space && !strcmp(space, "http://www.w3.org/2000/svg");
  if (!svg && (!space || strcmp(space, "http://www.w3.org/1999/xhtml"))) {
    return node_class_named(node->html.ns == HTML_NS_MATH ? "MathMLElement"
                                                          : "Element");
  }
  /* SVG and HTML share tag names such as a, script, style and title. */
  for (int i = 0; i < NODE_CLASSES; i++) {
    if ((!strncmp(node_classes[i].name, "SVG", 3)) == svg &&
        token_in(node_classes[i].tags, node->html.name)) {
      return i;
    }
  }
  if (svg) {
    return node_class_named("SVGElement");
  }
  return node_class_named(strchr(node->html.name, '-') ? "HTMLElement"
                                                       : "HTMLUnknownElement");
}

/* The number of a node's class. Its kind and tag never change. */
static int node_class_of(Node *node) {
  if (!node->class_number) {
    const char *name = node->xml ? "XMLDocument" : "HTMLDocument";
    switch (node->html.type) {
    case HTML_ELEMENT:
      return (node->class_number = element_class(node) + 1) - 1;
    case HTML_TEXT:
      name = node->cdata ? "CDATASection" : "Text";
      break;
    case HTML_COMMENT:
      name = "Comment";
      break;
    case HTML_PROCESSING_INSTRUCTION:
      name = "ProcessingInstruction";
      break;
    case HTML_DOCTYPE:
      name = "DocumentType";
      break;
    case HTML_DOCUMENT_FRAGMENT:
      name = node->shadow_host.type == ZX_USERDATA ? "ShadowRoot" : "DocumentFragment";
      break;
    default:
      break;
    }
    node->class_number = node_class_named(name) + 1;
  }
  return node->class_number - 1;
}

static const char *class_name_of(Node *node) {
  return node_classes[node_class_of(node)].name;
}

/* `new Text(data)` and the other nodes that a script constructs. */
static ZxValue new_node(ZxRuntime *r, ZxValue fn, const ZxValue *args, size_t count) {
  char name[64];
  member_name(fn.heap->items[0], name);
  if (!strcmp(name, "DocumentFragment")) {
    return allocate_node(r, HTML_DOCUMENT_FRAGMENT)->self;
  }
  if (!strcmp(name, "Document")) {
    Node *document = allocate_node(r, HTML_DOCUMENT);
    document->xml = 1;
    document->class_number = node_class_named("Document") + 1;
    return document->self;
  }
  ZxValue data =
      count && args[0].type != ZX_VOID ? zx_text(r, args[0]) : zx_utf8(r, "");
  return data_node(r, !strcmp(name, "Text") ? HTML_TEXT : HTML_COMMENT, data)->self;
}

static ZxValue option_constructor(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue node_filter(ZxRuntime *);

static void node_constants(ZxRuntime *r, ZxValue object) {
  static const struct {
    const char *name;
    int value;
  } constants[] = {{"ELEMENT_NODE", 1},
                   {"ATTRIBUTE_NODE", 2},
                   {"TEXT_NODE", 3},
                   {"CDATA_SECTION_NODE", 4},
                   {"ENTITY_REFERENCE_NODE", 5},
                   {"ENTITY_NODE", 6},
                   {"PROCESSING_INSTRUCTION_NODE", 7},
                   {"COMMENT_NODE", 8},
                   {"DOCUMENT_NODE", 9},
                   {"DOCUMENT_TYPE_NODE", 10},
                   {"DOCUMENT_FRAGMENT_NODE", 11},
                   {"NOTATION_NODE", 12},
                   {"DOCUMENT_POSITION_DISCONNECTED", 1},
                   {"DOCUMENT_POSITION_PRECEDING", 2},
                   {"DOCUMENT_POSITION_FOLLOWING", 4},
                   {"DOCUMENT_POSITION_CONTAINS", 8},
                   {"DOCUMENT_POSITION_CONTAINED_BY", 16},
                   {"DOCUMENT_POSITION_IMPLEMENTATION_SPECIFIC", 32}};

  for (size_t i = 0; i < sizeof constants / sizeof *constants; i++) {
    define_hidden(r, object, constants[i].name, zx_number(constants[i].value), 0);
  }
}

static ZxValue new_static_range(ZxRuntime *, ZxValue, const ZxValue *, size_t);
static ZxValue new_range(ZxRuntime *, ZxValue, const ZxValue *, size_t);

static ZxValue svg_geometry(ZxRuntime *r, ZxValue fn, const ZxValue *args,
                            size_t count) {
  (void)fn;
  (void)count;
  Node *owner = zx_userdata_data(args[1].heap->items[0], &node_class);
  if (!owner || owner->html.type != HTML_ELEMENT || owner->html.ns != HTML_NS_SVG ||
      strcmp(owner->html.name, "svg")) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  ZxValue document = tree_document(owner);
  Node *doc = document.type == ZX_USERDATA ? unwrap(document) : active_document(r);
  int kind = (int)args[0].number;
  if (kind >= GEO_COUNT) {
    int value_kind = kind - GEO_COUNT;
    ZxValue result =
        svg_value(r, doc, value_kind == SV_COUNT ? SV_TRANSFORM : value_kind, zx_void(),
                  zx_void(), 0);
    if (value_kind == SV_COUNT) {
      svg_transform_set(r, svg_slots(r, result, SV_TRANSFORM), 1,
                        args[1].heap->items + 1, args[1].heap->length - 1);
    }
    return result;
  }
  double m[16] = {0};
  if (kind == GEO_SVG_MATRIX) {
    geo_identity(m);
  }
  return geo_make(r, doc, kind, m, 1, NULL);
}

/* FragmentDirective is a per-document, read-only SameObject attribute. */
static ZxValue document_fragment_directive(ZxRuntime *r, ZxValue fn,
                                           const ZxValue *args, size_t count) {
  (void)fn;
  (void)count;
  Node *doc = zx_userdata_data(args[1].heap->items[0], &node_class);
  if (!doc || doc->html.type != HTML_DOCUMENT) {
    dom_exception(r, "TypeError", "Illegal invocation");
  }
  if (doc->fragment_directive.type == ZX_VOID) {
    Node *realm = doc->node_classes.type == ZX_ARRAY ? doc : active_document(r);
    ZxValue proto = node_prototype(r, realm, node_class_named("FragmentDirective"));
    doc->fragment_directive = zx_object(r, NULL, NULL, 0);
    link_parent(r, doc->fragment_directive, proto);
  }
  return doc->fragment_directive;
}

/* The class with this number in the window of DOCUMENT. */
static void make_node_class(ZxRuntime *r, Node *document, int number) {
  const char *name = node_classes[number].name, *parent = node_classes[number].parent;
  ZxValue fields = document->window.heap->items[0].heap->items[1];
  int above = node_class_named(parent);
  ZxValue base = !*parent    ? zx_void()
                 : above < 0 ? class_prototype(r, fields, parent)
                             : node_prototype(r, document, above);
  ZxValue key = zx_utf8(r, name);
  int geometry = geo_kind(name), svg = svg_type(name);
  ZxValue rect_args[] = {document->self, geometry >= 0
                                             ? zx_number(geometry)
                                             : zx_boolean(!strcmp(name, "DOMRect"))};
  ZxValue type =
      svg >= 0 || geometry >= GEO_SVG_POINT
          ? zx_native_closure(r, illegal_constructor, NULL, 0)
      : geometry >= 0 || token_in("DOMRect DOMRectReadOnly", name)
          ? zx_native_closure(r, new_rect, rect_args, 2)
      : token_in("Text Comment Document DocumentFragment", name)
          ? zx_native_closure(r, new_node, &key, 1)
      : !strcmp(name, "StaticRange") ? zx_native_closure(r, new_static_range, NULL, 0)
      : !strcmp(name, "Range") ? zx_native_closure(r, new_range, &document->self, 1)
      : !strcmp(name, "CSSStyleSheet")
          ? zx_native_closure(r, new_sheet, NULL, 0)
          : zx_native_closure(r, element_constructor, NULL, 0);
  give_prototype(r, type, key);
  define_hidden(r, fields, name, type, 1);
  ZxValue proto = field(r, type, "prototype");
  document->node_classes.heap->items[number] = proto;
  if (*parent) {
    link_parent(r, proto, base);
    ZxValue pair[] = {type, field(r, base, "constructor")};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PARENT_SET), pair, 2);
  }
  share_methods(r, proto, node_classes[number].methods);
  if (svg < 0 && geometry < 0 && (!*parent || !strcmp(name, "CSSKeyframesRule")) &&
      !token_in("DOMImplementation DOMRectReadOnly AbstractRange Selection "
                "CaretPosition FragmentDirective CSSRule DOMStringMap "
                "NodeIterator StyleSheet TreeWalker",
                name)) {
    /* All lists can be walked, those without a method `values` as well. */
    ZxValue values = own_function(r, proto, zx_utf8(r, "values"));
    ZxValue walk[] = {
        proto, well_known(r, "iterator"),
        property_of(r,
                    values.type == ZX_FUNCTION ? values : shared_function(r, "values"),
                    1, 0)};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), walk, 3);
  }
  if (token_in("HTMLFormElement HTMLSelectElement", name)) { /* That of arrays. */
    ZxValue walk[] = {
        proto, well_known(r, "iterator"),
        property_of(r, zx_get(r, zx_array(r, NULL, 0), zx_utf8(r, "values")), 1, 0)};
    zx_call(r, zx_builtin(r, ZX_BUILTIN_PROPERTY_DEFINE), walk, 3);
  }
  if (svg < 0 && geometry < 0 && !strncmp(name, "SVG", 3)) {
    svg_element_members(r, type, proto, name);
  }
  if (svg >= 0) {
    svg_members(r, type, proto, svg);
  } else if (geometry >= 0) {
    geo_members(r, type, proto, geometry);
  } else if (token_in("DOMRect DOMRectReadOnly", name)) {
    rect_members(r, type, proto, !strcmp(name, "DOMRect"));
  } else if (!strcmp(name, "SVGSVGElement")) {
    const char *factories[] = {"createSVGPoint",     "createSVGMatrix",
                               "createSVGRect",      "createSVGLength",
                               "createSVGAngle",     "createSVGNumber",
                               "createSVGTransform", "createSVGTransformFromMatrix"};
    const int kinds[] = {GEO_SVG_POINT,
                         GEO_SVG_MATRIX,
                         GEO_SVG_RECT,
                         GEO_COUNT + SV_LENGTH,
                         GEO_COUNT + SV_ANGLE,
                         GEO_COUNT + SV_NUMBER,
                         GEO_COUNT + SV_TRANSFORM,
                         GEO_COUNT + SV_COUNT};
    for (size_t i = 0; i < sizeof kinds / sizeof *kinds; i++) {
      ZxValue method =
          receiver_function(r, svg_geometry, zx_number(kinds[i]), factories[i],
                            kinds[i] == GEO_COUNT + SV_COUNT);
      define_with(r, proto, zx_utf8(r, factories[i]), property_of(r, method, 1, 1));
    }
  } else if (!strcmp(name, "Element")) {
    om_method(r, proto, "requestPointerLock", request_pointer_lock, zx_void(), 0);
  } else if (!strcmp(name, "Node")) {
    node_constants(r, type);
    node_constants(r, proto);
  } else if (token_in("HTMLMediaElement HTMLTrackElement", name)) {
    int track = !strcmp(name, "HTMLTrackElement");
    media_constants(r, type, proto, track);
    if (!track) {
      webidl_accessor(r, proto, "sinkId", media_sink, zx_boolean(0));
      om_method(r, proto, "setSinkId", media_sink, zx_boolean(1), 1);
    }
  } else if (!strcmp(name, "Range")) {
    const char *names[] = {"START_TO_START", "START_TO_END", "END_TO_END",
                           "END_TO_START"};
    for (int i = 0; i < 4; i++) {
      define_hidden(r, type, names[i], zx_number(i), 0);
      define_hidden(r, proto, names[i], zx_number(i), 0);
    }
  } else if (!strcmp(name, "CSSRule")) {
    rule_constants(r, type);
    rule_constants(r, proto);
  } else if (token_in("HTMLElement HTMLButtonElement", name)) {
    ZxValue tag = !strcmp(name, "HTMLElement") ? zx_null() : zx_utf8(r, "button");
    define_hidden(r, type, "extend", zx_native_closure(r, custom_extend, &tag, 1), 1);
  } else if (!strcmp(name, "HTMLScriptElement")) {
    define_hidden(r, type, "supports", zx_native_closure(r, script_supports, NULL, 0),
                  1);
  } else if (!strcmp(name, "Document")) {
    webidl_accessor(r, proto, "fragmentDirective", document_fragment_directive,
                    zx_void());
    define_hidden(r, type, "parseHTML", zx_native_closure(r, parse_html_safe, NULL, 0),
                  1);
    define_hidden(r, type, "parseHTMLUnsafe",
                  zx_native_closure(r, parse_html_unsafe, NULL, 0), 1);
  }
}

/* The prototype of the class with this number. While its window is being made, and in a
 * worker, there is none. */
static ZxValue node_prototype(ZxRuntime *r, Node *document, int number) {
  if (!document || document->node_classes.type != ZX_ARRAY) {
    return zx_void();
  }
  if (document->node_classes.heap->items[number].type == ZX_VOID) {
    make_node_class(r, document, number);
  }
  return document->node_classes.heap->items[number];
}

static void init_node_classes(ZxRuntime *r, Node *document) {
  document->node_classes = zx_array(r, NULL, 0);
  for (int i = 0; i < NODE_CLASSES + EVENT_CLASSES; i++) {
    push(r, document->node_classes, zx_void());
  }
}

/* The page of the program, whose window has the classes of all its nodes. */
static Node *active_document(ZxRuntime *r) {
  ZxValue document = host_state(r).heap->items[0];
  if (document.type == ZX_VOID) {
    document = zx_call(r, r->builtins[ZX_BUILTIN_DOCUMENT], NULL, 0);
  }
  return zx_userdata_data(document, &node_class);
}

/* The class or constructor NAME of a window that has not needed it before. */
static ZxValue window_class(ZxRuntime *r, Node *document, const char *name) {
  if (name[0] < 'A' || name[0] > 'Z' || document->node_classes.type != ZX_ARRAY) {
    return zx_void();
  }
  int image = !strcmp(name, "Image");
  if (image || !strcmp(name, "Option")) {
    /* What these make belongs to the class of its tag. */
    ZxValue proto = node_prototype(
        r, document,
        node_class_named(image ? "HTMLImageElement" : "HTMLOptionElement"));
    ZxValue type =
        zx_native_closure(r, image ? image_constructor : option_constructor, NULL, 0);
    define_hidden(r, type, "prototype", proto, 0);
    define_hidden(r, type, "name", zx_utf8(r, name), 0);
    define_hidden(r, document->window.heap->items[0].heap->items[1], name, type, 1);
    return type;
  }
  if (!strcmp(name, "NodeFilter")) {
    ZxValue filter = node_filter(r);
    define_hidden(r, document->window.heap->items[0].heap->items[1], name, filter, 1);
    return filter;
  }
  if (!strcmp(name, "WebKitCSSMatrix")) {
    const char *canonical = "DOMMatrix";
    ZxValue type = field(r, node_prototype(r, document, node_class_named(canonical)),
                         "constructor");
    define_hidden(r, document->window.heap->items[0].heap->items[1], name, type, 1);
    return type;
  }
  int number = node_class_named(name), event = event_class_named(name);
  ZxValue proto = number >= 0  ? node_prototype(r, document, number)
                  : event >= 0 ? event_prototype(r, event)
                               : zx_void();
  return proto.type == ZX_OBJECT ? field(r, proto, "constructor") : zx_void();
}

static int style_of_position(ZxValue);

static ZxValue list_prototype(ZxRuntime *r, ZxValue list) {
  if (style_of_position(list)) {
    return node_prototype(r, active_document(r),
                          node_class_named("CSSPositionTryDescriptors"));
  }
  return node_prototype(r, active_document(r),
                        NODE_CLASSES - LIST_CLASSES + list_class(list));
}
