#include "trace.h"

#if defined(COMPILE_PC) && defined(DEBUG)

#include "parser.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define COUNTERS_MAX 64
#define RULES_MAX 1024
#define TREES_MAX (1u << 18) /*distinct (name, tree) pairs kept, 32 bytes each*/
#define TREE_TEXT_MAX 90
#define TOP 14

int trace_enabled = 0;

static struct { const char *name; unsigned long n; } counter[COUNTERS_MAX];
static int counters = 0;

static struct { const char *text; unsigned long tries, hits; } rule[RULES_MAX];
static int rules = 0;

/*open addressing, key 0 is an empty slot*/
static struct { unsigned long key; unsigned long n; const char *name; char *text; } tree[TREES_MAX];
static unsigned trees = 0, tree_dropped = 0;

/*nodes is the size of every tree given, again the size of the ones seen before. size counts as hash_tree walks*/
static struct { const char *name; unsigned long calls, distinct, nodes, again; } called[COUNTERS_MAX];
static int calleds = 0;
static unsigned long size;

static void report(void);

__attribute__((constructor)) static void trace_init(void) {
    if(getenv("FLX_TRACE") != NULL) {
        trace_enabled = 1;
        atexit(report);
    }
}

static unsigned long mix(unsigned long h, unsigned long v) {
    h ^= v;
    h *= 0x100000001b3UL;
    return h;
}

/*structure and values, symbols by id and numbers by value*/
static unsigned long hash_tree(pcas_ast_t *e) {
    unsigned long h = 0xcbf29ce484222325UL;
    pcas_ast_t *k;
    mp_small p, q;

    size++;
    h = mix(h, (unsigned long)e->type);
    if(e->type == NODE_NUMBER) {
        if(mp_rat_to_ints(e->op.num, &p, &q) == MP_OK) {
            h = mix(h, (unsigned long)p);
            h = mix(h, (unsigned long)q);
        } else {
            h = mix(h, mp_int_count_bits(mp_rat_numer_ref(e->op.num)));
            h = mix(h, mp_int_count_bits(mp_rat_denom_ref(e->op.num)));
        }
        h = mix(h, is_approx(e));
    } else if(e->type == NODE_SYMBOL) {
        h = mix(h, (unsigned long)e->op.symbol);
    } else if(e->type == NODE_OPERATOR) {
        h = mix(h, (unsigned long)e->op.operator.type);
        for(k = ast_ChildGet(e, 0); k != NULL; k = k->next)
            h = mix(h, hash_tree(k));
        h = mix(h, 0xfe);
    }
    return h;
}

void trace_hit(const char *name) {
    int i;

    for(i = 0; i < counters; i++)
        if(counter[i].name == name || strcmp(counter[i].name, name) == 0) {
            counter[i].n++;
            return;
        }
    if(counters < COUNTERS_MAX) {
        counter[counters].name = name;
        counter[counters++].n = 1;
    }
}

void trace_rule(const char *text, int hit) {
    int i;

    for(i = 0; i < rules; i++)
        if(rule[i].text == text)
            break;
    if(i == rules) {
        if(rules == RULES_MAX)
            return;
        rule[rules++].text = text;
    }
    rule[i].tries++;
    rule[i].hits += hit != 0;
}

void trace_tree(const char *name, pcas_ast_t *e) {
    unsigned long key;
    unsigned slot;
    int i;
    int fresh = 0;

    if(e == NULL || e->type != NODE_OPERATOR) /*a leaf is always seen again, eval reaches every one*/
        return;
    for(i = 0; i < calleds; i++)
        if(called[i].name == name || strcmp(called[i].name, name) == 0)
            break;
    if(i == calleds) {
        if(calleds == COUNTERS_MAX)
            return;
        called[calleds++].name = name;
    }
    called[i].calls++;

    size = 0;
    key = mix(hash_tree(e), (unsigned long)(size_t)called[i].name) | 1;
    called[i].nodes += size;
    for(slot = (unsigned)(key % TREES_MAX); tree[slot].key != 0 && tree[slot].key != key; slot = (slot + 1) % TREES_MAX);
    if(tree[slot].key != 0)
        called[i].again += size;
    if(tree[slot].key == 0) {
        if(trees >= TREES_MAX - TREES_MAX / 8) {
            tree_dropped++;
            return;
        }
        tree[slot].key = key;
        tree[slot].name = called[i].name;
        trees++;
        called[i].distinct++;
        fresh = 1;
    }
    tree[slot].n++;
    if(fresh) {
        pcas_error_t err;
        unsigned len;
        uint8_t *out = export_to_binary(e, &len, str_table, &err);

        if(out != NULL && err == E_SUCCESS) {
            tree[slot].text = malloc(TREE_TEXT_MAX + 1);
            if(tree[slot].text != NULL) {
                len = len > TREE_TEXT_MAX ? TREE_TEXT_MAX : len;
                memcpy(tree[slot].text, out, len);
                tree[slot].text[len] = '\0';
            }
        }
        free(out);
    }
}

/*ids of the top biggest keys, biggest first. ids is used up*/
static void top_ids(unsigned long *keys, unsigned *ids, unsigned n, unsigned *out, unsigned top) {
    unsigned i, j, k;

    for(k = 0; k < top && k < n; k++) {
        j = 0;
        for(i = 0; i < n; i++)
            if(ids[i] != (unsigned)-1 && (ids[j] == (unsigned)-1 || keys[i] > keys[j]))
                j = i;
        if(ids[j] == (unsigned)-1)
            break;
        out[k] = ids[j];
        ids[j] = (unsigned)-1;
    }
}

static void report(void) {
    int i;
    unsigned s, k, j, n = 0, best[TOP], used;
    unsigned long *keys;
    unsigned *ids;

    fprintf(stderr, "\n== trace: counters\n");
    {
        unsigned long keyc[COUNTERS_MAX];
        unsigned idc[COUNTERS_MAX];

        for(i = 0; i < counters; i++) {
            keyc[i] = counter[i].n;
            idc[i] = (unsigned)i;
        }
        top_ids(keyc, idc, (unsigned)counters, best, TOP);
        for(k = 0; k < TOP && k < (unsigned)counters; k++)
            fprintf(stderr, "%12lu  %s\n", counter[best[k]].n, counter[best[k]].name);
    }

    fprintf(stderr, "\n== trace: calls with a tree, how many were a tree already seen (the redone work)\n");
    fprintf(stderr, "%12s %12s %8s %12s %8s  %s\n", "calls", "distinct", "repeat", "nodes", "repeat", "name");
    for(i = 0; i < calleds; i++)
        fprintf(stderr, "%12lu %12lu %7.1f%% %12lu %7.1f%%  %s\n", called[i].calls, called[i].distinct,
                called[i].calls ? 100.0 * (double)(called[i].calls - called[i].distinct) / (double)called[i].calls : 0.0,
                called[i].nodes, called[i].nodes ? 100.0 * (double)called[i].again / (double)called[i].nodes : 0.0, called[i].name);
    if(tree_dropped)
        fprintf(stderr, "(the table was full, %u calls with a new tree not counted)\n", tree_dropped);

    keys = malloc(sizeof *keys * (trees + 1));
    ids = malloc(sizeof *ids * (trees + 1));
    if(keys != NULL && ids != NULL) {
        for(s = 0; s < TREES_MAX; s++)
            if(tree[s].key != 0) {
                keys[n] = tree[s].n;
                ids[n++] = s;
            }
        used = n < TOP ? n : TOP;
        top_ids(keys, ids, n, best, used);
        fprintf(stderr, "\n== trace: the trees seen most often\n");
        for(k = 0; k < used; k++) {
            j = best[k];
            fprintf(stderr, "%10lu  %-12s %s\n", tree[j].n, tree[j].name, tree[j].text != NULL ? tree[j].text : "?");
        }
    }
    free(keys);
    free(ids);

    if(rules > 0) {
        unsigned long keyr[RULES_MAX];
        unsigned idr[RULES_MAX];

        fprintf(stderr, "\n== trace: identities tried (hits) most first\n");
        for(i = 0; i < rules; i++) {
            keyr[i] = rule[i].tries;
            idr[i] = (unsigned)i;
        }
        top_ids(keyr, idr, (unsigned)rules, best, TOP);
        for(k = 0; k < TOP && k < (unsigned)rules; k++)
            fprintf(stderr, "%12lu %10lu  %s\n", rule[best[k]].tries, rule[best[k]].hits, rule[best[k]].text);
        for(i = 0, n = 0; i < rules; i++)
            n += rule[i].hits == 0;
        fprintf(stderr, "%d of %d identities tried here never matched\n", (int)n, rules);
    }
}

#else

typedef int trace_empty_unit; /*an empty file is not valid C89*/

#endif
