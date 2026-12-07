/* Optional UI host. ZX execution never includes the layout or platform headers.
 */
#include "../ui/css/css.h"
#include "../accessibility.h"
#include "../bundle_internal.h"
#include "../elements.h"
#include "../platform.h"
#include "ui.h"
#include "events.h"
#include "frames.h"
#include "styles.h"
#include "../ui/svg.h"
#include "../ui/text_input.h"
#include "../ui/text_layout.h"
#include "../ui/select.h"
#include "../ui/choice.h"
#include "../ui/range.h"
#include "../ui/labels.h"
#include "../ui/bounds.h"
#include "../ui/dialog.h"
#include "../ui/popover.h"
#include "../ui/tree.h"
#include "../ui/pointer.h"
#include <stdint.h>
#include <math.h>
#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

static const char *const tags[] = {
#define X(n, k, m, p, s) #n,
    ELEMENTS(X)
#undef X
};
static Bundle *active;
static ZxRuntime *runtime;
static ZxValue events;
static ZxUiFrames frames;
static size_t stylesheet_count;
static char *focused_input;
static char *pending_focus;
static TextInput editor;
static SelectMenu dropdown;
static ChoiceState choices;
static RangeState ranges;
static UiBounds measurements;
static DialogState dialogs;
static PopoverState popovers;
static UiPointer pointer;
static int selecting;
static char *paste_target;
static char *editor_display;
static int editor_scroll, editor_scroll_y, editor_upstream, editor_preferred_x = -1;
static int scroll_y, scroll_max, viewport_w, viewport_h, reveal_focus;
static char *document_id;
static int node_flag(const Node *, int);
static ZxValue get(ZxValue value, const char *key) {
  return zx_get(runtime, value, zx_utf8(runtime, key));
}
static ZxValue evaluate(ZxValue value) {
  return value.type == ZX_FUNCTION ? zx_call(runtime, value, NULL, 0) : value;
}
static int numeric(ZxValue props, const char *name, int initial) {
  ZxValue value = evaluate(get(props, name));
  return value.type == ZX_NUMBER ? (int)value.number : initial;
}
static char *text(ZxValue value) {
  return zx_to_utf8(runtime, evaluate(value));
}
static unsigned long color(ZxValue value, unsigned long initial) {
  value = evaluate(value);
  if (value.type == ZX_VOID)
    return initial;
  char *s = text(value);
  char *end;
  unsigned long rgb = strtoul(s[0] == '#' ? s + 1 : s, &end, 16);
  if (*end)
    zx_error("invalid UI color %s", s);
  if (strlen(s) == 4 && s[0] == '#')
    rgb = ((rgb & 0xf00) << 12) | ((rgb & 0xf00) << 8) | ((rgb & 0xf0) << 8) |
          ((rgb & 0xf0) << 4) | ((rgb & 15) << 4) | (rgb & 15);
  free(s);
  return rgb;
}
void bundle_fatal(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  fputs("ziran UI: ", stderr);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}
Bundle *bundle_active(void) { return active; }
int bundle_eval(Bundle *b, const unsigned char *code, int length) {
  (void)b;
  (void)code;
  (void)length;
  zx_error("UI host received obsolete expression bytecode");
}
int bundle_tag_valid(int tag) {
  return tag >= 1 && tag <= (int)(sizeof tags / sizeof *tags);
}
void css_font_family(Style *style, const char *value) {
  char families[BUNDLE_MAX_FONTFAM][BUNDLE_FONTNAME]={{0}};
  char *copy = strdup(value), *save = NULL;
  int n = 0;
  for (char *p = strtok_r(copy, ",", &save); p && n < BUNDLE_MAX_FONTFAM;
       p = strtok_r(NULL, ",", &save)) {
    while (*p == ' ' || *p == '\'' || *p == '"')
      p++;
    size_t len = strlen(p);
    while (len &&
           (p[len - 1] == ' ' || p[len - 1] == '\'' || p[len - 1] == '"'))
      p[--len] = 0;
    snprintf(families[n++], BUNDLE_FONTNAME, "%s", p);
  }
  int index=1;
  while(index<active->nfontstacks && (active->fontstack_len[index]!=n || memcmp(active->fontstacks[index],families,sizeof families))) index++;
  if(index==active->nfontstacks) {
    if(index>=BUNDLE_MAX_FONTSTACKS) zx_error("too many font stacks");
    active->nfontstacks++;active->fontstack_len[index]=n;
    memcpy(active->fontstacks[index],families,sizeof families);
  }
  style->font = (unsigned char)index;
  style->flags |= STYLE_FONT;
  free(copy);
}
void bundle_run_handler(Bundle *b, int event, int arg) {
  (void)b;
  (void)arg;
  for (int i = 0; i < active->nnode; i++)
    if (active->node[i].event == event && (!ui_dialog_allows(active,i) || node_flag(&active->node[i],SEM_DISABLED) || node_flag(&active->node[i],SEM_ARIA_DISABLED))) return;
  if (event >= 0 && (size_t)event < events.heap->length)
    zx_call(runtime, events.heap->items[event], NULL, 0);
}
static void append(char **to, const char *part) {
  size_t a = strlen(*to), n = strlen(part);
  char *p = realloc(*to, a + n + 1);
  if (!p)
    zx_error("out of memory");
  memcpy(p + a, part, n + 1);
  *to = p;
}
static void sem(Node *node, int key, ZxValue value) {
  if (value.type == ZX_VOID)
    return;
  if(key==SEM_HASPOPUP && value.type==ZX_BOOLEAN) value=zx_text(runtime,value);
  if (value.type == ZX_NUMBER && (key==SEM_VALUE || key==SEM_VALUENOW || key==SEM_VALUEMIN || key==SEM_VALUEMAX || key==SEM_MIN || key==SEM_MAX || key==SEM_STEP || key==SEM_TABINDEX))
    value = zx_text(runtime,value);
  if (node->nsem >= BUNDLE_MAX_SEM)
    zx_error("too many semantic attributes");
  SemAttr *a = &node->sem[node->nsem++];
  a->key = (unsigned char)key;
  if (value.type == ZX_BOOLEAN) {
    a->type = SEM_BOOL;
    a->int_value = zx_truth(value);
  } else if (value.type == ZX_NUMBER) {
    a->type = SEM_INT;
    a->int_value = (int)value.number;
  } else {
    a->type = SEM_STRING;
    a->str = text(value);
  }
}
static void semantics(Node *node, ZxValue props) {
  static const char *names[] = {"id",
                                "role",
                                "href",
                                "for",
                                "alt",
                                "title",
                                "aria-label",
                                "aria-labelledby",
                                "aria-describedby",
                                "aria-details",
                                "aria-disabled",
                                "aria-checked",
                                "aria-expanded",
                                "aria-selected",
                                "aria-required",
                                "aria-hidden",
                                "aria-controls",
                                "aria-owns",
                                "aria-activedescendant",
                                "value",
                                "placeholder",
                                "name",
                                "type",
                                "target",
                                "rel",
                                "lang",
                                "level",
                                "aria-valuenow",
                                "aria-valuemin",
                                "aria-valuemax",
                                "aria-valuetext",
                                "aria-live",
                                "aria-current",
                                "aria-pressed",
                                "aria-orientation",
                                "readonly",
                                "disabled",
                                "checked",
                                "required"};
  for (size_t i = 0; i < sizeof names / sizeof *names; i++)
    sem(node, (int)i, evaluate(get(props, names[i])));
  static const struct { const char *name; int key; } extra[] = {
    {"maxLength",SEM_MAXLENGTH},{"minLength",SEM_MINLENGTH},{"min",SEM_MIN},
    {"max",SEM_MAX},{"step",SEM_STEP},{"pattern",SEM_PATTERN},
    {"autoComplete",SEM_AUTOCOMPLETE},{"inputMode",SEM_INPUTMODE},
    {"multiple",SEM_MULTIPLE},{"accept",SEM_ACCEPT},{"autoFocus",SEM_AUTOFOCUS},
    {"readOnly",SEM_READONLY},{"selected",SEM_SELECTED},{"label",SEM_LABEL},
    {"maxlength",SEM_MAXLENGTH},{"minlength",SEM_MINLENGTH},
    {"autocomplete",SEM_AUTOCOMPLETE},{"inputmode",SEM_INPUTMODE},{"autofocus",SEM_AUTOFOCUS},
    {"tabIndex",SEM_TABINDEX},{"tabindex",SEM_TABINDEX},{"aria-haspopup",SEM_HASPOPUP}
  };
  for (size_t i = 0; i < sizeof extra / sizeof *extra; i++)
    sem(node, extra[i].key, evaluate(get(props,extra[i].name)));
}
static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent);
static void build_inner(ZxValue *root, Node *parent, int depth, const CssNode *css_parent) {
  ZxValue value = *root;
  if (depth > 128)
    zx_error("UI tree too deep");
  value = evaluate(value);
  *root = value;
  if (value.type == ZX_VOID || value.type == ZX_NULL ||
      value.type == ZX_BOOLEAN)
    return;
  if (value.type == ZX_ARRAY) {
    for (size_t i = 0; i < value.heap->length; i++)
      build(value.heap->items[i], parent, depth + 1, css_parent);
    return;
  }
  if (value.type != ZX_OBJECT) {
    char *s = text(value);
    char *escaped = calloc(strlen(s) * 2 + 1, 1);
    if (!escaped)
      zx_error("out of memory");
    size_t j = 0;
    for (size_t i = 0; s[i]; i++) {
      escaped[j++] = s[i];
      if (s[i] == '%')
        escaped[j++] = '%';
    }
    append(&parent->text, escaped);
    free(escaped);
    free(s);
    return;
  }
  ZxValue props = get(value, "props"), tag = get(value, "tag");
  if (props.type != ZX_OBJECT || tag.type != ZX_STRING)
    zx_error("UI expression returned an ordinary object");
  ZxValue when = evaluate(get(props, "when"));
  if (when.type != ZX_VOID && !zx_truth(when))
    return;
  char *name = text(tag);
  if (!strcmp(name,"dialog") && !zx_truth(evaluate(get(props,"open")))) {free(name);return;}
  ZxValue popover=evaluate(get(props,"popover"));
  if(popover.type!=ZX_VOID) {
    char *mode=text(popover);
    if(strcmp(mode,"manual")) zx_error("controlled popovers require popover=manual");
    free(mode);
    if(!zx_truth(evaluate(get(props,"popoverOpen")))) {free(name);return;}
  }
  if (!strcmp(name, "window")) {
    if (parent)
      zx_error("nested windows are unsupported");
    active->has_window = 1;
    active->scene.w = numeric(props, "w", 400);
    active->scene.h = numeric(props, "h", 300);
    active->scene.bg = color(get(props, "bg"), 0x202020);
    ZxValue title = evaluate(get(props, "title"));
    active->scene.title = title.type == ZX_VOID ? strdup("Ziran") : text(title);
    free(name);
    Node root = {0};
    root.text = strdup("");
    CssNode body = {.tag="body",.id="",.classes=""};
    build(get(value, "children"), &root, depth + 1, &body);
    if (*root.text)
      zx_error("window text must be inside an element");
    free(root.text);
    active->nrootkids = root.nkids;
    memcpy(active->rootkids, root.kids, (size_t)root.nkids * sizeof *root.kids);
    return;
  }
  if (!parent)
    zx_error("root UI element must be window");
  if (active->nnode >= BUNDLE_MAX_NODE || active->nstyle >= BUNDLE_MAX_STYLE)
    zx_error("UI scene too large");
  int id = active->nnode++;
  Node *node = &active->node[id];
  memset(node, 0, sizeof *node);
  node->text = strdup("");
  node->event = node->drag_event = node->drop_event = node->input_event = node->change_event = node->key_event = node->cancel_event =
      0xffff;
  node->arg=id;
  for(int i=0;i<4;i++) node->pointer_event[i]=0xffff;
  node->value_slot = -1;
  node->tag = 0;
  for (size_t i = 0; i < sizeof tags / sizeof *tags; i++)
    if (!strcmp(name, tags[i]))
      node->tag = (int)i + 1;
  if (!node->tag)
    zx_error("unsupported UI element %s", name);
  node->svg=svg_create(name);
  if(node->svg) for(size_t i=0;i<props.heap->length;i++) {
    char *key=text(props.heap->keys[i]);
    if(strncmp(key,"on",2)) {
      ZxValue v=evaluate(props.heap->items[i]);
      if(v.type!=ZX_VOID && v.type!=ZX_NULL) {char *value=text(v);svg_attribute(node->svg,key,value);free(value);}
    }
    free(key);
  }
  free(name);
  node->style_id = active->nstyle++;
  ZxValue id_prop = evaluate(get(props, "id"));
  char *css_id = id_prop.type == ZX_VOID ? strdup("") : text(id_prop);
  ZxValue class_prop = evaluate(get(props, "className"));
  char *classes = class_prop.type == ZX_VOID ? strdup("") : text(class_prop);
  unsigned control_state=pointer.state[id];
  const char *tag_name=tags[node->tag-1];
  semantics(node,props);
  if((!strcmp(tag_name,"input") || !strcmp(tag_name,"textarea") || !strcmp(tag_name,"select") || !strcmp(tag_name,"button") || !strcmp(tag_name,"dialog")) && id_prop.type==ZX_VOID) {
    char generated[48];snprintf(generated,sizeof generated,"ziran-control-%d",id);
    sem(node,SEM_ID,zx_utf8(runtime,generated));
  }
  if(range_kind(node)) {
    ZxValue initial=evaluate(get(props,"defaultValue"));
    char *initial_text=initial.type==ZX_VOID?strdup(""):text(initial);
    range_prepare(&ranges,node,initial_text,evaluate(get(props,"value")).type!=ZX_VOID);
    free(initial_text);
  }
  if(!strcmp(tag_name,"button") || !strcmp(tag_name,"input") || !strcmp(tag_name,"textarea") || !strcmp(tag_name,"select"))
    control_state |= zx_truth(evaluate(get(props,"disabled"))) ? CSS_DISABLED : CSS_ENABLED;
  int choice=choice_kind(node);
  if(choice) {
    ZxValue checked=evaluate(get(props,"checked"));
    ZxValue group_prop=evaluate(get(props,"name"));
    char *group=group_prop.type==ZX_VOID?strdup(""):text(group_prop);
    int value=choice_prepare(&choices,select_string(node,SEM_ID),group,choice==2,checked.type!=ZX_VOID,
      zx_truth(checked.type==ZX_VOID?evaluate(get(props,"defaultChecked")):checked));
    free(group);
    int found=0;
    for(int i=0;i<node->nsem;i++) if(node->sem[i].key==SEM_CHECKED) {node->sem[i].type=SEM_BOOL;node->sem[i].int_value=value;found=1;}
    if(!found) sem(node,SEM_CHECKED,zx_boolean(value));
    if(value) control_state|=CSS_CHECKED;
    if(choice==1 && zx_truth(evaluate(get(props,"indeterminate")))) {
      node->indeterminate=1;control_state|=CSS_INDETERMINATE;
    }
  } else if(zx_truth(evaluate(get(props,"checked")))) control_state|=CSS_CHECKED;
  char *css_inline=zx_css_inline(runtime,props);
  CssNode css_node = {.tag=tag_name,.id=css_id,.classes=classes,.parent=css_parent,.state=control_state,.inline_style=css_inline};
  css_node.attributes=zx_css_attributes(runtime,props,&css_node.attribute_count);
  css_compute(&css_node, &active->style[node->style_id]);
  css_node.computed=&active->style[node->style_id];
  if (!strcmp(tags[node->tag - 1], "img")) {
    ZxValue source = evaluate(get(props,"src"));
    ZxValue reference = get(source,"__ziranResource");
    if (reference.type != ZX_NUMBER || reference.number < 0 ||
        reference.number >= runtime->program.resource_count || floor(reference.number) != reference.number)
      zx_error("img src must be an imported image resource");
    uint32_t index = (uint32_t)reference.number;
    ZxResource *resource = &runtime->program.resources[index];
    if (strcmp(resource->mime,"image/png") && strcmp(resource->mime,"image/webp"))
      zx_error("unsupported image resource MIME type");
    if (!resource->length) zx_error("empty image resource");
    node->image = (AppImage){.bytes=resource->bytes,.length=resource->length,
        .mime=resource->mime,.resource=(int)index};
    ZxValue tint = evaluate(get(props,"imageColor"));
    if (tint.type != ZX_VOID) {
      char *hex = text(tint);
      size_t length = strlen(hex);
      if (hex[0] != '#' || (length != 4 && length != 7)) zx_error("invalid image color");
      for (size_t i = 1; i < length; i++)
        if (!((hex[i] >= '0' && hex[i] <= '9') || (hex[i] >= 'a' && hex[i] <= 'f') || (hex[i] >= 'A' && hex[i] <= 'F')))
          zx_error("invalid image color");
      free(hex);node->image.tinted=1;node->image.tint=color(tint,0);
    }
    const char *names[] = {"srcX","srcY","srcWidth","srcHeight"};
    int *crop[] = {&node->image.sx,&node->image.sy,&node->image.sw,&node->image.sh};
    for (int i = 0; i < 4; i++) {
      ZxValue v = evaluate(get(props,names[i]));
      if (v.type == ZX_VOID) continue;
      if (v.type != ZX_NUMBER || !isfinite(v.number) || v.number < 0 || v.number > 32767 || floor(v.number) != v.number)
        zx_error("invalid image source rectangle");
      *crop[i] = (int)v.number;
    }
  }
  node->dialog_open=!strcmp(tags[node->tag-1],"dialog");
  node->popover_open=zx_truth(evaluate(get(props,"popoverOpen")));
  if(node->popover_open) {
    if(popover.type==ZX_VOID) zx_error("popoverOpen requires popover=manual");
    node->popover_anchor=text(get(props,"popoverAnchor"));
    char *placement=text(get(props,"popoverPlacement"));
    if(strcmp(placement,"bottom-start") && strcmp(placement,"bottom-end") &&
       strcmp(placement,"top-start") && strcmp(placement,"top-end")) zx_error("invalid popover placement");
    node->popover_end=strstr(placement,"end")!=NULL;
    node->popover_above=!strncmp(placement,"top",3);free(placement);
  }
  static const char *pointer_names[]={"onPointerDown","onPointerMove","onPointerUp","onPointerCancel"};
  for(int i=0;i<4;i++) {
    ZxValue handler=get(props,pointer_names[i]);
    if(handler.type==ZX_FUNCTION) {
      node->pointer_event[i]=(int)events.heap->length;
      zx_set(runtime,events,zx_number((double)events.heap->length),handler);
    }
  }
  ZxValue click = get(props, "onClick");
  if (click.type == ZX_FUNCTION) {
    node->event = (int)events.heap->length;
    zx_set(runtime, events, zx_number((double)events.heap->length), click);
  }
  ZxValue keydown=get(props,"onKeyDown");
  if(keydown.type==ZX_FUNCTION) {
    node->key_event=(int)events.heap->length;
    zx_set(runtime,events,zx_number((double)events.heap->length),keydown);
  }
  ZxValue frame=get(props,"onFrame");
  if(frame.type==ZX_FUNCTION) {
    zx_frames_add(&frames,id,(int)events.heap->length);
    zx_set(runtime,events,zx_number((double)events.heap->length),frame);
  }
  ZxValue cancel=get(props,"onCancel");
  if(cancel.type==ZX_FUNCTION) {
    node->cancel_event=(int)events.heap->length;
    zx_set(runtime,events,zx_number((double)events.heap->length),cancel);
  }
  ZxValue dismiss=get(props,"onDismiss");
  node->dismiss_event=0xffff;
  if(dismiss.type==ZX_FUNCTION) {
    node->dismiss_event=(int)events.heap->length;
    zx_set(runtime,events,zx_number((double)events.heap->length),dismiss);
  }
  ZxValue input = get(props, "onInput");
  if (input.type == ZX_FUNCTION) {
    node->input_event = (int)events.heap->length;
    zx_set(runtime, events, zx_number((double)events.heap->length), input);
  }
  ZxValue change = get(props, "onChange");
  if (change.type == ZX_FUNCTION) {
    node->change_event = (int)events.heap->length;
    zx_set(runtime, events, zx_number((double)events.heap->length), change);
  }
  if (!strcmp(tags[node->tag-1],"select") && numeric(props,"size",1)>1)
    zx_error("select listboxes are not implemented");
  ZxValue input_value = evaluate(get(props, "value"));
  if (!strcmp(tags[node->tag - 1], "input") && !range_kind(node) && input_value.type != ZX_VOID) {
    build(input_value, node, depth + 1, &css_node);
  }
  if (parent->nkids >= BUNDLE_MAX_KIDS)
    zx_error("too many child elements");
  parent->kids[parent->nkids++] = id;
  build(get(value, "children"), node, depth + 1, &css_node);
  zx_css_attributes_free((CssAttribute *)css_node.attributes,css_node.attribute_count);
  free(css_id);
  free(classes);
  free(css_inline);
  /* The shared painter consumes inline text on its enclosing block. */
  static const int kinds[] = {
#define X(n, k, m, p, s) k,
      ELEMENTS(X)
#undef X
  };
  Style *computed=&active->style[node->style_id];
  if (kinds[node->tag - 1] == ELEM_INLINE && (!(computed->flags&STYLE_DISPLAY) || computed->display==STYLE_DISPLAY_DEFAULT))
    append(&parent->text, node->text);
}
static void build(ZxValue value, Node *parent, int depth, const CssNode *css_parent) {
  ZxRoots roots = {runtime->roots, &value, 1};
  runtime->roots = &roots;
  build_inner(&value, parent, depth, css_parent);
  runtime->roots = roots.parent;
}
static void clear(void) {
  for (int i = 0; i < active->nlines; i++) free(active->linepool[i]);
  for (int i = 0; i < active->nnode; i++) {
    svg_dispose(active->node[i].svg);
    free(active->node[i].text);
    free(active->node[i].option_label);
    free(active->node[i].option_value);
    free(active->node[i].range);
    free(active->node[i].popover_anchor);
    for (int j = 0; j < active->node[i].nsem; j++)
      if (active->node[i].sem[j].type == SEM_STRING)
        free((void *)active->node[i].sem[j].str);
  }
  free(active->scene.title);
  /* Font IDs in cached computed styles remain valid for the UI lifetime. */
  size_t after_fonts=offsetof(Bundle,fontstacks)+sizeof active->fontstacks;
  memset(active,0,offsetof(Bundle,nfontstacks));
  memset((char *)active+after_fonts,0,sizeof *active-after_fonts);
  if(!active->nfontstacks) active->nfontstacks=1;
  active->iter = -1;
  active->focus_node = active->focus_slot = -1;
}
static void refresh(void) {
  clear();
  frames.count=0;
  choice_begin(&choices);
  range_begin(&ranges);
  if (runtime->styles.type == ZX_ARRAY)
    for (size_t i = stylesheet_count; i < runtime->styles.heap->length; i++) {
      char *sheet = text(runtime->styles.heap->items[i]);
      css_add_text(sheet);
      free(sheet);
      stylesheet_count=i+1;
    }
  events = zx_array(runtime, NULL, 0);
  runtime->retained = events;
  build(runtime->root, NULL, 0, NULL);
  choice_end(&choices);
  range_end(&ranges);
  select_prepare(&dropdown,active);
  runtime->retained = events;
  zx_collect(runtime);
}
static const char *node_string(const Node *node, int key) {
  for (int i = 0; i < node->nsem; i++)
    if (node->sem[i].key == key && node->sem[i].type == SEM_STRING)
      return node->sem[i].str;
  return "";
}
static int node_flag(const Node *node, int key) {
  for (int i = 0; i < node->nsem; i++)
    if (node->sem[i].key == key)
      return node->sem[i].type == SEM_BOOL || node->sem[i].type == SEM_INT
        ? node->sem[i].int_value != 0 : 1;
  return 0;
}
static size_t input_maximum(const Node *node) {
  for (int i = 0; i < node->nsem; i++)
    if (node->sem[i].key == SEM_MAXLENGTH && node->sem[i].type == SEM_INT)
      return node->sem[i].int_value < 0 ? SIZE_MAX : (size_t)node->sem[i].int_value;
  return SIZE_MAX;
}
static Node *input_node(void) {
  if (!focused_input) return NULL;
  for (int i = 0; i < active->nnode; i++)
    if (!strcmp(node_string(&active->node[i], SEM_ID), focused_input))
      return &active->node[i];
  return NULL;
}
static void focus_input(int index) {
  if(index>=0 && index<active->nnode && (choice_kind(&active->node[index]) || range_kind(&active->node[index]))) index=-1;
  if (index >= 0 && index < active->nnode && node_flag(&active->node[index],SEM_DISABLED)) index = -1;
  if (index >= 0 && index < active->nnode && focused_input &&
      !strcmp(node_string(&active->node[index], SEM_ID),focused_input)) return;
  free(focused_input);
  focused_input = NULL;
  text_input_dispose(&editor);
  selecting = 0;
  editor_scroll = 0;
  editor_scroll_y = editor_upstream = 0; editor_preferred_x = -1;
  if (index >= 0 && index < active->nnode && !node_flag(&active->node[index], SEM_DISABLED)) {
    reveal_focus = 1;
    const char *id = node_string(&active->node[index], SEM_ID);
    if (*id) {
      focused_input = strdup(id);
      text_input_sync(&editor, node_string(&active->node[index], SEM_VALUE));
      text_input_select(&editor, strlen(editor.value), 0);
    }
  }
}
static void input_tab(int backwards) {
  int index=ui_dialog_tab(&dialogs,active,backwards);
  focus_input(-1);free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
  if(index>=0) {
    if(select_tag(&active->node[index],"select")) select_focus(&dropdown,active,index,0);
    else if(select_tag(&active->node[index],"input") || select_tag(&active->node[index],"textarea")) focus_input(index);
  }
  reveal_focus=1;
}
static void input_publish(Node *node) {
  if (node->input_event == 0xffff) return;
  ZxValue value = zx_utf8(runtime, editor.value);
  zx_call(runtime, events.heap->items[node->input_event], &value, 1);
}
static void input_insert(const char *typed) {
  Node *node = input_node();
  if (!node || node_flag(node,SEM_DISABLED) || node_flag(node,SEM_READONLY)) return;
  size_t length = strlen(typed), count = 0;
  char *clean = malloc(length + 1);
  if (!clean) zx_error("out of memory");
  int multiline = !strcmp(tags[node->tag - 1], "textarea");
  for (size_t i = 0; i < length; i++) {
    if (multiline && typed[i] == '\r') {
      clean[count++] = '\n';
      if (typed[i+1] == '\n') i++;
    } else if ((unsigned char)typed[i] >= 32 || (multiline && (typed[i] == '\n' || typed[i] == '\t')))
      clean[count++] = typed[i];
  }
  clean[count] = 0;
  text_input_replace(&editor, clean, input_maximum(node));
  editor_upstream = 0; editor_preferred_x = -1;
  free(clean);
  input_publish(node);
}
static void input_layout(TextLayout *layout) {
  AppEditor *view = &active->scene.editor;
  text_layout_init(layout,editor.value,view->w-view->padding_left-view->padding_right,view->multiline,
      (TextFont){view->font,view->size,view->weight,view->italic,view->letter_spacing});
}
static void input_key(unsigned long key, const char *typed) {
  unsigned modifiers = platform_modifiers();
  int shift = (modifiers & PlatformShift) != 0, control = (modifiers & PlatformControl) != 0;
  if (key == 0xff09 || key == 0xfe20) { input_tab(shift || key == 0xfe20); return; }
  Node *node = input_node();
  if (!node || node_flag(node, SEM_DISABLED)) return;
  text_input_sync(&editor, node_string(node, SEM_VALUE));
  int editable = !node_flag(node,SEM_READONLY);
  if (key != 0xff52 && key != 0xff54) editor_preferred_x = -1;
  unsigned long lower = key >= 'A' && key <= 'Z' ? key + 32 : key;
  if (control && lower == 'a') { editor.anchor = 0; editor.cursor = strlen(editor.value); }
  else if (control && (lower == 'c' || lower == 'x')) {
    if (!strcmp(node_string(node,SEM_TYPE),"password")) return;
    char *selected = text_input_selected(&editor);
    if (*selected) platform_clipboard_write(selected);
    free(selected);
    if (lower == 'x' && editable) { text_input_replace(&editor,"",SIZE_MAX); input_publish(node); }
  } else if (control && lower == 'v' && editable) {
    free(paste_target);
    paste_target = strdup(focused_input);
    platform_clipboard_read();
  } else if (control && (lower == 'z' || lower == 'y') && editable) {
    text_input_undo(&editor, lower == 'y' || shift);
    editor_upstream = 0;
    input_publish(node);
  } else if (key == 0xff51 || key == 0xff53) {
    text_input_move(&editor,key == 0xff51 ? -1 : 1,control,shift); editor_upstream = 0;
  } else if (key == 0xff50 || key == 0xff57 || key == 0xff52 || key == 0xff54) {
    TextLayout layout; input_layout(&layout);
    size_t row = text_layout_row(&layout,editor.cursor,editor_upstream);
    TextLine line = layout.lines[row];
    if (key == 0xff50 || key == 0xff57) {
      text_input_select(&editor,control ? (key == 0xff50 ? 0 : layout.length)
          : key == 0xff50 ? line.start : line.end,shift);
      editor_upstream = !control && key == 0xff57 && row+1 < layout.count && line.next == line.end;
    } else if (active->scene.editor.multiline) {
      if (editor_preferred_x < 0) editor_preferred_x = text_layout_width(&layout,line.start,editor.cursor);
      size_t target = key == 0xff52 ? (row ? row-1 : 0) : (row+1 < layout.count ? row+1 : row);
      size_t offset = text_layout_hit(&layout,target,editor_preferred_x,&editor_upstream);
      text_input_select(&editor,offset,shift);
    }
    text_layout_dispose(&layout);
  }
  else if (key == 0xff1b) focus_input(-1);
  else if ((key == 0xff08 || key == 0xffff) && editable) {
    text_input_delete(&editor,key == 0xff08 ? -1 : 1,control);
    editor_upstream = 0;
    input_publish(node);
  } else if (key == 0xff0d && editable && !strcmp(tags[node->tag - 1],"textarea")) input_insert("\n");
  else if (editable && !control && !(modifiers & PlatformAlt) && *typed) input_insert(typed);
}
static void input_metrics(AppEditor *view, const AppButton *button, const Node *node) {
  Style *style = &active->style[node->style_id];
  view->x=button->x; view->y=button->y; view->w=button->w; view->h=button->h;
  view->font=button->font; view->size=button->size; view->weight=button->weight; view->italic=button->italic;
  view->letter_spacing=style->letter_spacing;
  view->line_height=(style->flags&STYLE_LINE_HEIGHT) && style->line_height>=0 ? (int)lroundf(style->line_height*(style->line_height_relative?view->size:1)) : platform_text_height(view->font,view->size,view->weight,view->italic);
  view->multiline = !strcmp(tags[node->tag-1],"textarea");
  view->padding_top = style->flags & STYLE_PADDING ? style->padding[0] : 4;
  view->padding_right = style->flags & STYLE_PADDING ? style->padding[1] : 4;
  view->padding_bottom = style->flags & STYLE_PADDING ? style->padding[2] : 4;
  view->padding_left = style->flags & STYLE_PADDING ? style->padding[3] : 4;
  if (view->padding_top<0) view->padding_top=0;
  if (view->padding_right<0) view->padding_right=0;
  if (view->padding_bottom<0) view->padding_bottom=0;
  if (view->padding_left<0) view->padding_left=0;
}
static void input_position(const AppButton *button, int x, int y, int extend) {
  if (!editor.value) return;
  input_metrics(&active->scene.editor,button,input_node());
  AppEditor *view = &active->scene.editor;
  int password = !strcmp(node_string(input_node(),SEM_TYPE),"password");
  char *masked = password ? text_input_mask(editor.value) : NULL;
  TextLayout layout;
  text_layout_init(&layout,masked ? masked : editor.value,view->w-view->padding_left-view->padding_right,
      view->multiline,(TextFont){view->font,view->size,view->weight,view->italic,view->letter_spacing});
  int height = view->line_height>0 ? view->line_height : 1;
  int row = view->multiline ? (y-button->y-view->padding_top+editor_scroll_y)/height : 0;
  if (row < 0) row = 0;
  size_t best = text_layout_hit(&layout,(size_t)row,x-button->x-view->padding_left+editor_scroll,&editor_upstream);
  text_layout_dispose(&layout); free(masked); editor_preferred_x = -1;
  if (password) {
    size_t byte = 0;
    for (size_t i = 0; i < best && editor.value[byte]; i++)
      do { byte++; } while (((unsigned char)editor.value[byte] & 0xc0) == 0x80);
    best = byte;
  }
  text_input_select(&editor,best,extend);
}
void zx_ui_update(void) {
  for (int pass = 0;; pass++) {
    ui_bounds_begin(&measurements,scroll_y);
    css_viewport(viewport_w>0 ? viewport_w : active->scene.w,viewport_h>0 ? viewport_h : active->scene.h);
    refresh();
    if (viewport_w > 0) active->scene.w = viewport_w;
    if (viewport_h > 0) active->scene.h = viewport_h;
    int focus_changed=ui_dialog_sync(&dialogs,active);
    focus_changed|=ui_popover_sync(&popovers,&dialogs,active);
    if(focus_changed) {
      reveal_focus=1;
      int index=ui_dialog_focused(&dialogs,active);
      focus_input(-1);free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
      if(index>=0 && (select_tag(&active->node[index],"input") || select_tag(&active->node[index],"textarea"))) focus_input(index);
      else if(index>=0 && select_tag(&active->node[index],"select")) select_focus(&dropdown,active,index,0);
    }
    bundle_layout_all(active);
    if(pending_focus) {
      for(int i=0;i<active->nnode;i++) if(!strcmp(node_string(&active->node[i],SEM_ID),pending_focus) && ui_dialog_focusable(active,i)) {
        ui_dialog_focus(&dialogs,active,i,1);
        focus_input(-1);free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
        if(select_tag(&active->node[i],"select")) select_focus(&dropdown,active,i,0);
        else if(select_tag(&active->node[i],"input") || select_tag(&active->node[i],"textarea")) focus_input(i);
        reveal_focus=1;break;
      }
      free(pending_focus);pending_focus=NULL;
    }
    const char *id = active->nrootkids ? node_string(&active->node[active->rootkids[0]],SEM_ID) : "";
    if (!document_id || strcmp(document_id,id)) {
      free(document_id); document_id = strdup(id); scroll_y = 0;
      if (!document_id) zx_error("out of memory");
    }
    int bottom = 0;
    for (int i = 0; i < active->nnode; i++) {
      Node *node = &active->node[i];
      if (node->y+node->h > bottom) bottom = node->y+node->h;
    }
    scroll_max = bottom > active->scene.h ? bottom-active->scene.h : 0;
    Node *focused = input_node();
    int select_index=select_focused(&dropdown,active);
    int keyboard_focus=dialogs.keyboard ? ui_dialog_focused(&dialogs,active) : -1;
    Node *reveal=focused ? focused : select_index>=0 ? &active->node[select_index] : keyboard_focus>=0 ? &active->node[keyboard_focus] : NULL;
    int in_popover=reveal && ui_popover_owns(&popovers,active,(int)(reveal-active->node));
    if (reveal && reveal_focus && !active->modal_root && !in_popover) {
      if (reveal->y < scroll_y) scroll_y = reveal->y;
      if (reveal->y+reveal->h > scroll_y+active->scene.h) scroll_y = reveal->y+reveal->h-active->scene.h;
    }
    int reveal_dialog=reveal_focus && active->modal_root && !in_popover;
    int reveal_popover=reveal_focus;
    reveal_focus = 0;
    if (scroll_y < 0) scroll_y = 0;
    if (scroll_y > scroll_max) scroll_y = scroll_max;
    ui_dialog_layout(&dialogs,active,scroll_y,reveal_dialog);
    ui_popover_layout(&popovers,&dialogs,active,scroll_y,reveal_popover);
    int bounds_changed=ui_bounds_commit(&measurements,active,scroll_y);
    int old_y=pointer.y;pointer.y+=scroll_y;
    int states_changed=ui_pointer_sync(&pointer,active,ui_dialog_focused(&dialogs,active),dialogs.keyboard);
    pointer.y=old_y;
    if (!bounds_changed && !states_changed) break;
    if (pass == 7) zx_error("measured UI layout did not settle");
  }
  Node *focused = input_node();
  for (int i = 0; i < active->scene.ntext; i++) {
    AppText *item = &active->scene.text[i];item->y -= scroll_y;
    if (item->clip_w > 0) item->clip_y -= scroll_y;
  }
  for (int i = 0; i < active->scene.nrect; i++) active->scene.rect[i].y -= scroll_y;
  for (int i = 0; i < active->scene.nimage; i++) active->scene.image[i].y -= scroll_y;
  for (int i = 0; i < active->scene.nbutton; i++) active->scene.button[i].y -= scroll_y;
  for (int i = 0; i < active->nnode; i++) active->node[i].y -= scroll_y;
  free(editor_display);
  editor_display = NULL;
  if (focused) {
    text_input_sync(&editor,node_string(focused,SEM_VALUE));
    for (int i = 0; i < active->scene.nbutton; i++) {
      AppButton *b = &active->scene.button[i];
      if (b->kind != 3 || b->arg != focused - active->node) continue;
      active->scene.editor.visible = 1;
      input_metrics(&active->scene.editor,b,focused);
      Style *input_style = &active->style[focused->style_id];
      active->scene.editor.bg = input_style->flags & STYLE_BG ? input_style->bg : 0x222222;
      active->scene.editor.color = b->foreground;
      active->scene.editor.text = editor.value;
      active->scene.editor.cursor = editor.cursor; active->scene.editor.anchor = editor.anchor;
      if (!strcmp(node_string(focused,SEM_TYPE),"password")) {
        size_t length = strlen(editor.value);
        editor_display = calloc(length + 1,1);
        if (!editor_display) zx_error("out of memory");
        size_t count = 0, cursor = 0, anchor = 0;
        for (size_t at = 0; at < length; at++) {
          if (((unsigned char)editor.value[at] & 0xc0) == 0x80) continue;
          if (at < editor.cursor) cursor++;
          if (at < editor.anchor) anchor++;
          editor_display[count++] = '*';
        }
        active->scene.editor.text = editor_display;
        active->scene.editor.cursor = cursor; active->scene.editor.anchor = anchor;
      }
      AppEditor *view = &active->scene.editor;
      TextLayout layout;
      int space = view->w-view->padding_left-view->padding_right;
      if (space<1) space=1;
      text_layout_init(&layout,view->text,space,view->multiline,
          (TextFont){view->font,view->size,view->weight,view->italic,view->letter_spacing});
      size_t row = text_layout_row(&layout,view->cursor,editor_upstream);
      int caret = text_layout_width(&layout,layout.lines[row].start,view->cursor);
      if (view->multiline) {
        int height=view->line_height>0 ? view->line_height : 1;
        int available=view->h-view->padding_top-view->padding_bottom;
        if (available<height) available=height;
        int top=(int)row*height;
        if (top<editor_scroll_y) editor_scroll_y=top;
        if (top+height>editor_scroll_y+available) editor_scroll_y=top+height-available;
        int maximum=(int)layout.count*height-available;
        if (editor_scroll_y>maximum) editor_scroll_y=maximum>0 ? maximum : 0;
        editor_scroll=0;
      }
      if (caret < editor_scroll) editor_scroll = caret;
      if (!view->multiline && caret >= editor_scroll + space) editor_scroll = caret - space + 1;
      active->scene.editor.scroll = editor_scroll;
      active->scene.editor.scroll_y = editor_scroll_y;
      active->scene.editor.upstream = editor_upstream;
      text_layout_dispose(&layout);
      break;
    }
  } else if (focused_input) focus_input(-1);
  select_paint(&dropdown,active);
  ui_dialog_focus_paint(&dialogs,active);
  active->scene.cursor=ui_pointer_cursor(&pointer,active);
  if (platform_apply(&active->scene) < 0)
    zx_error("cannot apply UI scene");
  platform_redraw(&active->scene);
}
static ZxValue ui_viewport(ZxRuntime *r) {
  ZxValue keys[] = {zx_utf8(r,"width"),zx_utf8(r,"height")};
  ZxValue values[] = {zx_number(viewport_w > 0 ? viewport_w : active->scene.w),
                     zx_number(viewport_h > 0 ? viewport_h : active->scene.h)};
  return zx_object(r,keys,values,2);
}
static ZxValue ui_bounds(ZxRuntime *r, const char *id) {
  UiBox box;
  if (!ui_bounds_read(&measurements,id,&box)) return zx_void();
  ZxValue keys[] = {zx_utf8(r,"x"),zx_utf8(r,"y"),zx_utf8(r,"width"),zx_utf8(r,"height")};
  ZxValue values[] = {zx_number(box.x),zx_number(box.y),zx_number(box.width),zx_number(box.height)};
  return zx_object(r,keys,values,4);
}
static void ui_focus(ZxRuntime *r,const char *id) {
  (void)r;
  free(pending_focus);pending_focus=strdup(id);
  if(!pending_focus) zx_error("cannot allocate focus request");
}
void zx_ui_open(ZxRuntime *r) {
  css_reset();stylesheet_count=0;
  runtime = r;
  active = calloc(1, sizeof *active);
  if (!active)
    zx_error("out of memory");
  r->viewport = ui_viewport;
  r->bounds = ui_bounds;
  r->focus = ui_focus;
  refresh();
  if (!platform_open(&active->scene))
    zx_error("cannot open UI platform");
  zx_ui_update();
}
void zx_ui_scroll(int pixels) {
  if (select_scroll(&dropdown,pixels)) {zx_ui_update();return;}
  if (ui_popover_scroll(&popovers,active,pointer.x,pointer.y,pixels)) {zx_ui_update();return;}
  if (ui_dialog_scroll(&dialogs,pixels)) {zx_ui_update();return;}
  double next = (double)scroll_y+pixels;
  scroll_y = next < 0 ? 0 : next > scroll_max ? scroll_max : (int)next;
  zx_ui_update();
}
void zx_ui_resize(int width, int height) {
  if (width <= 0 || height <= 0 || (width == viewport_w && height == viewport_h)) return;
  viewport_w = width; viewport_h = height; reveal_focus = 1;
  zx_ui_update();
}
void zx_ui_text(ZxValue value) {
  if (!focused_input) return;
  for (int i = 0; i < active->nnode; i++) {
    Node *node = &active->node[i];
    if (!strcmp(node_string(node, SEM_ID), focused_input) && node->input_event != 0xffff) {
      if (node_flag(node,SEM_READONLY) || node_flag(node,SEM_DISABLED)) return;
      if (value.type != ZX_STRING || value.heap->length > input_maximum(node)) return;
      zx_call(runtime, events.heap->items[node->input_event], &value, 1);
      reveal_focus = 1;
      zx_ui_update();
      return;
    }
  }
}
const char *zx_ui_focused_input(void) { return focused_input ? focused_input : ""; }
const char *zx_ui_input_tag(void) {
  Node *node = input_node();
  return node ? tags[node->tag - 1] : "";
}
static void select_commit(int option) {
  int index=select_focused(&dropdown,active);
  if (index<0) return;
  Node *node=&active->node[index];
  int changed=node->select_choice!=option;
  select_store(&dropdown,active,option);
  if (!changed) return;
  ZxValue roots[] = {zx_utf8(runtime,active->node[option].option_value),
    node->input_event==0xffff ? (ZxValue){.type=ZX_VOID} : events.heap->items[node->input_event],
    node->change_event==0xffff ? (ZxValue){.type=ZX_VOID} : events.heap->items[node->change_event]};
  ZxRoots scope={runtime->roots,roots,3};runtime->roots=&scope;
  if (roots[1].type==ZX_FUNCTION) zx_call(runtime,roots[1],roots,1);
  if (roots[2].type==ZX_FUNCTION) zx_call(runtime,roots[2],roots,1);
  runtime->roots=scope.parent;
}
int zx_ui_dismiss(void) {
  if (dropdown.open) {dropdown.open=0;zx_ui_update();return 1;}
  if(popovers.count) {
    int at=ui_node_find(active,popovers.layers[popovers.count-1].id);
    if(at>=0 && active->node[at].dismiss_event!=0xffff) zx_call(runtime,events.heap->items[active->node[at].dismiss_event],NULL,0);
    zx_ui_update();return 1;
  }
  if (!active->modal_root) return 0;
  int event=active->node[active->modal_root-1].cancel_event;
  if(event!=0xffff) zx_call(runtime,events.heap->items[event],NULL,0);
  zx_ui_update();return 1;
}
static int choice_activate(Node *node) {
  int kind=choice_kind(node);
  if(!kind || node_flag(node,SEM_DISABLED) || node_flag(node,SEM_ARIA_DISABLED)) return 0;
  if(kind==2 && node_flag(node,SEM_CHECKED)) return 1;
  int checked=choice_store(&choices,node_string(node,SEM_ID));
  ZxValue roots[]={zx_boolean(checked),node->input_event==0xffff?(ZxValue){.type=ZX_VOID}:events.heap->items[node->input_event],
    node->change_event==0xffff?(ZxValue){.type=ZX_VOID}:events.heap->items[node->change_event]};
  ZxRoots guard={runtime->roots,roots,3};runtime->roots=&guard;
  if(roots[1].type==ZX_FUNCTION) zx_call(runtime,roots[1],roots,1);
  if(roots[2].type==ZX_FUNCTION) zx_call(runtime,roots[2],roots,1);
  runtime->roots=guard.parent;
  return 1;
}
static void range_publish(Node *node,double value,int input,int change) {
  if(input) range_store(&ranges,node,value);
  ZxValue roots[]={zx_text(runtime,zx_number(value)),
    !input || node->input_event==0xffff?zx_void():events.heap->items[node->input_event],
    !change || node->change_event==0xffff?zx_void():events.heap->items[node->change_event]};
  ZxRoots guard={runtime->roots,roots,3};runtime->roots=&guard;
  if(roots[1].type==ZX_FUNCTION) zx_call(runtime,roots[1],roots,1);
  if(roots[2].type==ZX_FUNCTION) zx_call(runtime,roots[2],roots,1);
  runtime->roots=guard.parent;
}
int zx_ui_range(int index,double value,int direction) {
  if(index<0 || index>=active->nnode || !ui_dialog_allows(active,index)) return 0;
  Node *node=&active->node[index];
  if(!range_kind(node) || !node->range || node->w<=0 || node->h<=0 || node_flag(node,SEM_DISABLED) || node_flag(node,SEM_ARIA_DISABLED)) return 0;
  if(direction) range_key(node,direction<0?0xff51:0xff53,&value);
  else {if(!isfinite(value)) return 0;value=range_clamp(node->range,value);}
  ui_dialog_focus(&dialogs,active,index,1);focus_input(-1);
  if(value!=node->range->value) range_publish(node,value,1,1);
  reveal_focus=1;zx_ui_update();return 1;
}
int zx_ui_activate(int index) {
  if(index<0 || index>=active->nnode || !ui_dialog_allows(active,index)) return 0;
  Node *node=&active->node[index];
  if((node->event==0xffff && !choice_kind(node)) || node->w<=0 || node->h<=0 || node_flag(node,SEM_DISABLED) || node_flag(node,SEM_ARIA_DISABLED)) return 0;
  ui_dialog_focus(&dialogs,active,index,1);focus_input(-1);
  free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
  ZxValue payload=zx_click_event(runtime,node->x+node->w/2,node->y+node->h/2,0,platform_modifiers());
  if(node->event!=0xffff) zx_event_call(runtime,events.heap->items[node->event],payload);
  choice_activate(node);
  reveal_focus=1;zx_ui_update();return 1;
}
int zx_ui_key_event(unsigned long key,const char *text) {
  int focused=ui_dialog_focused(&dialogs,active);
  if(focused>=0 && ui_dialog_allows(active,focused)) {
    Node *node=&active->node[focused];
    if(node->key_event!=0xffff && !node_flag(node,SEM_DISABLED)) {
      ZxValue payload=zx_key_event(runtime,key,text,platform_modifiers());
      int handled=zx_truth(zx_event_call(runtime,events.heap->items[node->key_event],payload));
      if(handled) reveal_focus=1;
      if(handled || (popovers.count && (key==0xff09 || key==0xfe20))) zx_ui_update();
      return handled;
    }
  }
  return 0;
}
void zx_ui_key(unsigned long key,const char *text) {
  if(zx_ui_key_event(key,text)) return;
  if(key==0xff1b && zx_ui_dismiss()) return;
  int current=ui_dialog_focused(&dialogs,active);
  if(current>=0 && range_kind(&active->node[current]) && ui_dialog_allows(active,current)) {
    Node *node=&active->node[current];double value;
    if(!node_flag(node,SEM_DISABLED) && !node_flag(node,SEM_ARIA_DISABLED) && range_key(node,key,&value)) {
      if(value!=node->range->value) range_publish(node,value,1,1);
      reveal_focus=1;zx_ui_update();return;
    }
  }
  if(!focused_input && current>=0 && choice_kind(&active->node[current])==2 &&
     (key==0xff51 || key==0xff52 || key==0xff53 || key==0xff54)) {
    const char *group=node_string(&active->node[current],SEM_NAME);
    int direction=(key==0xff51 || key==0xff52)?-1:1;
    if(*group) for(int i=1;i<=active->nnode;i++) {
      int at=(current+direction*i+active->nnode)%active->nnode;
      Node *node=&active->node[at];
      if(choice_kind(node)==2 && !strcmp(node_string(node,SEM_NAME),group) &&
         node->w>0 && node->h>0 && !node_flag(node,SEM_DISABLED) && ui_dialog_allows(active,at)) {
        zx_ui_activate(at);return;
      }
    }
  }
  if(!focused_input && !dropdown.open && (key==0xff0d || key==' ')) {
    int index=ui_dialog_focused(&dialogs,active);
    if(index>=0 && (select_tag(&active->node[index],"button") || choice_kind(&active->node[index]) || active->node[index].svg)) {
      zx_ui_activate(index);return;
    }
  }
  int option=-1,result=select_key(&dropdown,active,key,platform_modifiers() & (PlatformControl|PlatformAlt) ? "" : text,&option);
  if (result==2) select_commit(option);
  if (!result) {
    if (key==0xff55 || key==0xff56) {zx_ui_scroll((key==0xff55 ? -1 : 1)*active->scene.h*4/5);return;}
    input_key(key,text);
  }
  reveal_focus=1;zx_ui_update();
}
static void popover_outside(int x,int y) {
  if(dropdown.open) return;
  for(size_t attempts=popovers.count;attempts>0 && popovers.count;attempts--) {
    int at=ui_node_find(active,popovers.layers[popovers.count-1].id);
    if(at<0) return;
    Node *node=&active->node[at];
    int anchor=ui_node_find(active,node->popover_anchor);
    if(ui_popover_hit(&popovers,active,x,y)==at) return;
    if(anchor>=0) {
      Node *a=&active->node[anchor];
      if(x>=a->x && y>=a->y && x<a->x+a->w && y<a->y+a->h) return;
    }
    if(node->dismiss_event==0xffff) return;
    size_t before=popovers.count;
    zx_call(runtime,events.heap->items[node->dismiss_event],NULL,0);zx_ui_update();
    if(before==popovers.count) return;
  }
}
void zx_ui_click(int x, int y) {
  if (x < 0 || y < 0 || x >= active->scene.w || y >= active->scene.h) return;
  int option=-1,result=select_click(&dropdown,active,x,y,&option);
  if (result) {if (result==2) select_commit(option);zx_ui_update();return;}
  popover_outside(x,y);
  int popup=ui_popover_hit(&popovers,active,x,y);
  for (int i = active->scene.nbutton - 1; i >= 0; i--) {
    AppButton *b = &active->scene.button[i];
    if (x < b->x || y < b->y || x >= b->x + b->w || y >= b->y + b->h) continue;
    if(!ui_dialog_allows(active,b->arg) || (popup>=0 && !ui_node_contains(active,popup,b->arg))) continue;
    if(b->kind==5 && !svg_hit(active,b->arg,x,y)) continue;
    if(node_flag(&active->node[b->arg],SEM_DISABLED) || node_flag(&active->node[b->arg],SEM_ARIA_DISABLED)) return;
    ui_dialog_focus(&dialogs,active,b->arg,0);
    free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
    if(b->kind==8) {
      focus_input(-1);
      Node *node=&active->node[b->arg];double value=range_pointer(node,x);
      if(value!=node->range->value) range_publish(node,value,1,1);
    } else if(b->kind==7) {
      int index=label_target(active,b->arg);
      if(index>=0 && !node_flag(&active->node[index],SEM_DISABLED)) {
        ui_dialog_focus(&dialogs,active,index,0);
        if(choice_kind(&active->node[index]) || select_tag(&active->node[index],"button")) zx_ui_activate(index);
        else if(select_tag(&active->node[index],"select")) {focus_input(-1);select_focus(&dropdown,active,index,0);}
        else focus_input(index);
      }
    } else if(b->kind==6) {
      focus_input(-1);
      Node *node=&active->node[b->arg];
      if(node->event!=0xffff) zx_event_call(runtime,events.heap->items[node->event],zx_click_event(runtime,x,y,1,platform_modifiers()));
      choice_activate(node);
    } else if (b->kind == 4) {
      if (node_flag(&active->node[b->arg],SEM_DISABLED)) return;
      focus_input(-1);select_focus(&dropdown,active,b->arg,1);
    } else if (b->kind == 3) {
      focus_input(b->arg);
      input_position(b,x,y,(platform_modifiers() & PlatformShift) != 0);
      selecting = focused_input != NULL;
    }
    else {
      focus_input(-1);
      if (b->event != 0xffff) {
        ZxValue payload=zx_click_event(runtime,x,y,1,platform_modifiers());
        zx_event_call(runtime,events.heap->items[b->event],payload);
      }
    }
    zx_ui_update();
    return;
  }
  focus_input(-1);free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
  zx_ui_update();
}
static Node *pointer_capture(void) {
  if(pointer.capture) for(int i=0;i<active->nnode;i++)
    if(!strcmp(node_string(&active->node[i],SEM_ID),pointer.capture)) return &active->node[i];
  return NULL;
}
static void pointer_call(Node *node,int kind,int x,int y) {
  if(!node || node->pointer_event[kind]==0xffff || node_flag(node,SEM_DISABLED) || node_flag(node,SEM_ARIA_DISABLED)) return;
  ZxValue handler=events.heap->items[node->pointer_event[kind]];
  zx_event_call(runtime,handler,zx_click_event(runtime,x,y,1,platform_modifiers()));
}
int zx_ui_pointer_down(int x,int y) {
  popover_outside(x,y);
  int popup=ui_popover_hit(&popovers,active,x,y);
  pointer.x=x;pointer.y=y;pointer.valid=pointer.down=1;
  for(int i=active->scene.nbutton-1;i>=0;i--) {
    AppButton *b=&active->scene.button[i];
    if(x<b->x || y<b->y || x>=b->x+b->w || y>=b->y+b->h || !ui_dialog_allows(active,b->arg)) continue;
    if(popup>=0 && !ui_node_contains(active,popup,b->arg)) continue;
    Node *node=&active->node[b->arg];
    if(range_kind(node) && !node_flag(node,SEM_DISABLED) && !node_flag(node,SEM_ARIA_DISABLED)) {
      free(pointer.capture);pointer.capture=strdup(node_string(node,SEM_ID));
      ui_dialog_focus(&dialogs,active,b->arg,0);focus_input(-1);
      free(dropdown.id);dropdown.id=NULL;dropdown.open=0;
      ranges.start=node->range->value;ranges.changed=0;
      double value=range_pointer(node,x);
      if(value!=node->range->value) {ranges.changed=1;range_publish(node,value,1,0);}
      zx_ui_update();return 1;
    }
    if(node->pointer_event[0]!=0xffff && !node_flag(node,SEM_DISABLED)) {
      free(pointer.capture);pointer.capture=strdup(node_string(node,SEM_ID));
      ui_dialog_focus(&dialogs,active,b->arg,0);
      pointer_call(node,0,x,y);zx_ui_update();return 1;
    }
    break;
  }
  zx_ui_update();return 0;
}
void zx_ui_pointer_move(int x,int y) {
  if(pointer.valid && pointer.x==x && pointer.y==y) return;
  pointer.x=x;pointer.y=y;pointer.valid=1;
  Node *captured=pointer_capture();
  if(captured && range_kind(captured)) {
    int changed=0;
    if(!node_flag(captured,SEM_DISABLED) && !node_flag(captured,SEM_ARIA_DISABLED)) {
      double value=range_pointer(captured,x);
      if(value!=captured->range->value) {changed=ranges.changed=1;range_publish(captured,value,1,0);}
    }
    if(changed || ui_pointer_sync(&pointer,active,ui_dialog_focused(&dialogs,active),dialogs.keyboard)) zx_ui_update();
    return;
  }
  if(captured) {pointer_call(captured,1,x,y);zx_ui_update();return;}
  if(selecting) {
    Node *node=input_node();
    if(node) for(int i=0;i<active->scene.nbutton;i++) {
      AppButton *b=&active->scene.button[i];
      if(b->kind==3 && b->arg==node-active->node) {input_position(b,x,y,1);zx_ui_update();return;}
    }
  }
  if(ui_pointer_sync(&pointer,active,ui_dialog_focused(&dialogs,active),dialogs.keyboard)) zx_ui_update();
}
void zx_ui_pointer_up(int x,int y,int cancelled) {
  Node *captured=pointer_capture();
  pointer.x=x;pointer.y=y;pointer.down=0;selecting=0;
  if(cancelled) pointer.valid=0;
  if(captured && range_kind(captured)) {
    if(!cancelled && !node_flag(captured,SEM_DISABLED) && !node_flag(captured,SEM_ARIA_DISABLED)) {
      double value=range_pointer(captured,x);
      int input=value!=captured->range->value;
      range_publish(captured,value,input,(ranges.changed || input) && value!=ranges.start);
    }
  } else pointer_call(captured,cancelled?3:2,x,y);
  free(pointer.capture);pointer.capture=NULL;zx_ui_update();
}
void zx_ui_pointer_leave(void) {if(!pointer.capture) {pointer.valid=0;zx_ui_update();}}
int zx_ui_frames_pending(void) {return active && zx_frames_pending(&frames,active);}
int zx_ui_frame(double time) {
  if(!zx_ui_frames_pending()) return 0;
  if(!zx_frames_call(&frames,active,runtime,events,time)) return 0;
  zx_ui_update();return 1;
}
void zx_ui_close(void) {
  platform_close();
  select_dispose(&dropdown);
  choice_dispose(&choices);
  range_dispose(&ranges);
  ui_popover_dispose(&popovers);
  ui_dialog_dispose(&dialogs);
  ui_pointer_dispose(&pointer);
  zx_frames_dispose(&frames);
  css_reset();stylesheet_count=0;
  focus_input(-1);
  clear();
  free(active);
  active = NULL;
  runtime->viewport = NULL;
  runtime->bounds = NULL;
  runtime->focus = NULL;
  free(pending_focus);pending_focus=NULL;
  ui_bounds_dispose(&measurements);
  runtime = NULL;
  free(paste_target); paste_target = NULL;
  free(editor_display); editor_display = NULL;
  free(document_id); document_id = NULL;
  scroll_y = scroll_max = viewport_w = viewport_h = reveal_focus = 0;
}
int zx_ui_run(ZxRuntime *r) {
  zx_ui_open(r);
  double next_frame=0;
  for (;;) {
    int x = 0, y = 0;
    unsigned long key = 0;
    int timeout=1000;
    if(zx_ui_frames_pending()) timeout=(int)fmax(0,fmin(17,ceil(next_frame-zx_frame_clock())));
    int event = platform_poll(timeout, &x, &y, &key, NULL, 0);
    if (event & PlatformQuit) break;
    if (event & PlatformResize) zx_ui_resize(x,y);
    if (event & PlatformExpose) platform_redraw(&active->scene);
    if (event & PlatformKey) zx_ui_key(key,platform_text_input());
    if (event & PlatformScroll) zx_ui_scroll(y);
    if (event & PlatformClick && !zx_ui_pointer_down(x,y)) zx_ui_click(x,y);
    if (event & PlatformMove) zx_ui_pointer_move(x,y);
    if (event & PlatformRelease) zx_ui_pointer_up(x,y,0);
    if (event & PlatformLeave) zx_ui_pointer_leave();
    if (event & PlatformPaste) {
      if (focused_input && paste_target && !strcmp(focused_input,paste_target)) {
        if (*platform_clipboard_text()) input_insert(platform_clipboard_text());
        zx_ui_update();
      }
      free(paste_target); paste_target = NULL;
    }
    double now=zx_frame_clock();
    if(zx_ui_frames_pending() && now>=next_frame) {zx_ui_frame(now);next_frame=now+1000.0/60;}
  }
  zx_ui_close();
  return 0;
}
