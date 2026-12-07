#include "internal.h"
#include <strings.h>
static int has_class(const char *classes, const char *want) {
    const char *s = classes;

    if (!s) return 0;
    while (*s) {
        const char *a;
        size_t n;
        while (isspace((unsigned char)*s)) s++;
        a = s;
        while (*s && !isspace((unsigned char)*s)) s++;
        n = (size_t)(s - a);
        if (strlen(want) == n && strncmp(a, want, n) == 0) return 1;
    }
    return 0;
}

unsigned css_pseudo(const char *name,size_t length) {
    static const struct {const char *name;unsigned bit;} pseudos[]={
        {"hover",CSS_HOVER},{"active",CSS_ACTIVE},{"focus",CSS_FOCUS},
        {"focus-visible",CSS_FOCUS_VISIBLE},{"disabled",CSS_DISABLED},
        {"enabled",CSS_ENABLED},{"checked",CSS_CHECKED}};
    for(size_t i=0;i<sizeof pseudos/sizeof *pseudos;i++)
        if(strlen(pseudos[i].name)==length && !strncmp(name,pseudos[i].name,length)) return pseudos[i].bit;
    return 0;
}
static int delimiter(char c) {return !c || c=='.' || c=='#' || c==':';}
static int match_compound(const CssNode *node,const Compound *c,int *spec) {
    const char *q=c->text;int score=0;
    if(*q=='*') q++;
    else if(!delimiter(*q)) {
        const char *start=q;while(!delimiter(*q)) q++;
        size_t n=(size_t)(q-start);
        if(!node->tag || strlen(node->tag)!=n || strncasecmp(node->tag,start,n)) return 0;
        score++;
    }
    while(*q) {
        char type=*q++;const char *start=q;while(!delimiter(*q)) q++;
        size_t n=(size_t)(q-start);if(!n) return 0;
        if(type==':') {
            if(n==4 && !strncmp(start,"root",4)) {if(node->parent) return 0;}
            else {unsigned bit=css_pseudo(start,n);if(!bit || !(node->state&bit)) return 0;}
            score+=10;
        } else if(type=='.') {
            char name[96];if(n>=sizeof name) return 0;memcpy(name,start,n);name[n]=0;
            if(!has_class(node->classes,name)) return 0;
            score+=10;
        } else if(type=='#') {
            if(!node->id || strlen(node->id)!=n || strncmp(node->id,start,n)) return 0;
            score+=100;
        } else return 0;
    }
    if(spec) *spec=score;
    return 1;
}

static int parse_selector(const char *s, Compound *c, int *count) {
    int nc = 0;
    int child = 0;

    while (*s) {
        const char *a;
        size_t n;
        while (isspace((unsigned char)*s)) s++;
        if (!*s) break;
        a = s;
        while (*s && !isspace((unsigned char)*s) && *s != '>') s++;
        n = (size_t)(s - a);
        if (!n) {
            if (*s == '>') {
                child = 1;
                s++;
                continue;
            }
            return 0;
        }
        if (nc >= CSS_MAX_COMPOUND) return 0;
        if (n >= sizeof c[nc].text) return 0;
        memcpy(c[nc].text, a, n);
        c[nc].text[n] = 0;
        c[nc].child = nc ? child : 0;
        child = 0;
        nc++;
        while (isspace((unsigned char)*s)) s++;
        if (*s == '>') {
            child = 1;
            s++;
        }
    }
    *count = nc;
    return nc > 0;
}

static int match_at(const CssNode *node, const Compound *c, int i, int *spec) {
    int own = 0;

    if (!match_compound(node, &c[i], &own)) return 0;
    if (i == 0) {
        if (spec) *spec += own;
        return 1;
    }
    if (c[i].child) {
        if (node->parent && match_at(node->parent, c, i - 1, spec)) {
            if (spec) *spec += own;
            return 1;
        }
        return 0;
    }
    for (const CssNode *p = node->parent; p; p = p->parent) {
        int trial = spec ? *spec : 0;
        if (match_at(p, c, i - 1, &trial)) {
            if (spec) *spec = trial + own;
            return 1;
        }
    }
    return 0;
}

int css_match(const char *selector, const CssNode *node,
                               int *best_spec) {
    char buf[CSS_MAX_SELECTOR];
    char *save;
    int matched = 0;
    int best = 0;

    snprintf(buf, sizeof buf, "%s", selector);
    save = NULL;
    for (char *part = strtok_r(buf, ",", &save); part; part = strtok_r(NULL, ",", &save)) {
        Compound c[CSS_MAX_COMPOUND];
        int nc = 0;
        int spec = 0;
        part = trim(part);
        if (!parse_selector(part, c, &nc)) continue;
        if (match_at(node, c, nc - 1, &spec)) {
            matched = 1;
            if (spec > best) best = spec;
        }
    }
    if (matched && best_spec) *best_spec = best;
    return matched;
}

