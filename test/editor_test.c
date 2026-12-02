/* runs a script of editor steps, prints what the engine gets, and draws the editor
   (with its cursor), the engine string and the simplified result.

   ./build-pc/editor-test [--png out.png] [--scale 2] step step step ...

   steps:
     t:2x+1     type these characters (- is subtract, ~ is negate, * is times)
     frac pow sqrt nroot abs logb       insert that template
     tm:integral tm:limit tm:sum tm:product tm:derivat   the templates with 2 to 4 slots
     f:sin      insert a function (any engine name: sin, asin, ln, log, int, ...)
     pi E I     the constants pi, e, i
     L R U D    arrows        bs  backspace     del  delete     clear
     arg        prints ed_command_arg, what a command (the sum template too) gets
     fold       solve( typed out -> the command item, prints what ed_command says */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "engine/ast.h"
#include "engine/parser.h"
#include "engine/cas/cas.h"
#include "engine/cas/identities.h"
#include "editor/editor.h"
#include "core/names.h"
#include "shell/theme.h"
#include "render/ast_boxes.h"
#include "render/draw.h"
#include "platform/screen.h"

#define MARGIN 4

static bool step(editor_t *ed, const char *s) {
    if(strncmp(s, "t:", 2) == 0) {
        for(s += 2; *s != '\0'; s++) {
            char c = *s == '-' ? ED_SUB : *s == '~' ? ED_NEG : *s;
            if(!ed_insert_char(ed, c))
                fprintf(stderr, "  couldn't type '%c'\n", *s);
        }
        return true;
    }
    if(strncmp(s, "f:", 2) == 0)       return ed_insert(ed, ED_FUNC, s + 2);
    if(strcmp(s, "frac") == 0)         return ed_insert(ed, ED_FRAC, NULL);
    if(strcmp(s, "pow") == 0)          return ed_insert(ed, ED_POW, NULL);
    if(strcmp(s, "sqrt") == 0)         return ed_insert(ed, ED_SQRT, NULL);
    if(strcmp(s, "nroot") == 0)        return ed_insert(ed, ED_NROOT, NULL);
    if(strcmp(s, "abs") == 0)          return ed_insert(ed, ED_ABS, NULL);
    if(strcmp(s, "logb") == 0)         return ed_insert(ed, ED_LOGB, NULL);
    if(strncmp(s, "tm:", 3) == 0)      return ed_insert(ed, ED_TMPL, s + 3);
    if(strcmp(s, "pi") == 0)           return ed_insert_char(ed, CH_PI);
    if(strcmp(s, "E") == 0)            return ed_insert_char(ed, CH_EULER);
    if(strcmp(s, "I") == 0)            return ed_insert_char(ed, CH_IMAG);
    if(strcmp(s, "L") == 0)            { ed_left(ed); return true; }
    if(strcmp(s, "R") == 0)            { ed_right(ed); return true; }
    if(strcmp(s, "U") == 0)            { ed_up(ed); return true; }
    if(strcmp(s, "D") == 0)            { ed_down(ed); return true; }
    if(strcmp(s, "tab") == 0)          { ed_tab(ed, 1); return true; }
    if(strcmp(s, "btab") == 0)         { ed_tab(ed, -1); return true; }
    if(strcmp(s, "bs") == 0)           { ed_backspace(ed); return true; }
    if(strcmp(s, "del") == 0)          { ed_delete(ed); return true; }
    if(strcmp(s, "clear") == 0)        { ed_clear(ed); return true; }

    if(strcmp(s, "arg") == 0)          { char *a = ed_command_arg(ed); printf("arg: %s\n", a != NULL ? a : "-"); free(a); return true; }
    if(strcmp(s, "fold") == 0)         { bool f = ed_fold_command(ed); printf("fold: %d, command: %s\n", f, ed_command(ed) ? ed_command(ed) : "-"); return true; }

    if(strcmp(s, "roundtrip") == 0) {    /* save the line as bytes, load it back, compare what the engine would get */
        unsigned char buf[512];
        size_t n = ed_row_save(ed->root, buf, sizeof buf), used = 0;
        ed_row_t *r = ed_row_load(buf, n, &used);
        char *a = ed_row_to_engine(ed->root), *b = r != NULL ? ed_row_to_engine(r) : NULL;

        printf("roundtrip: %u bytes, %s\n", (unsigned)n, a != NULL && b != NULL && strcmp(a, b) == 0 && used == n ? "same" : "DIFFERENT");
        free(a);
        free(b);
        ed_row_free(r);
        return true;
    }

    fprintf(stderr, "unknown step %s\n", s);
    return false;
}

int main(int argc, char **argv) {
    const char *png = NULL;
    int i = 1, scale = 2, y = MARGIN;
    editor_t ed;
    box_t *b;
    char *engine;

    for(; i + 1 < argc && strncmp(argv[i], "--", 2) == 0; i += 2) {
        if(strcmp(argv[i], "--png") == 0)
            png = argv[i + 1];
        else if(strcmp(argv[i], "--scale") == 0)
            scale = atoi(argv[i + 1]);
    }

    ed_init(&ed);
    names_init();   /* so typed words turn into names like in the app */
    for(; i < argc; i++)
        if(!step(&ed, argv[i]))
            return 1;

    engine = ed_to_engine(&ed);
    printf("%s\n", engine != NULL ? engine : "(unfinished)");

    if(png != NULL)
        screen_set_view(SCREEN_W * scale, SCREEN_H * scale, (float)scale);
    screen_begin();
    theme_apply(0);
    screen_clear();

    /* the input line, with its cursor */
    b = ed_layout(&ed, &draw_font, true);
    screen_color(COL_FG);
    draw_box(b, MARGIN, y + b->ascent);
    y += b->ascent + b->descent + 6;
    layout_free(b);

    /* what the engine gets */
    screen_color(COL_DIM);
    draw_text(MARGIN, y, engine != NULL ? engine : "(unfinished)", draw_label_font());
    y += 16;

    /* and the simplified result */
    if(engine != NULL) {
        pcas_error_t err;
        pcas_ast_t *e = parse((const uint8_t *)engine, strlen(engine), str_table, &err);

        if(err == E_SUCCESS && e != NULL) {
            simplify(e, SIMP_ALL);
            simplify_canonical_form(e, CANONICAL_ALL);
            b = layout_build(e, &draw_font);
            screen_color(COL_FG);
            draw_box(b, SCREEN_W - MARGIN - b->width, y + b->ascent);
            layout_free(b);
            ast_Cleanup(e);
        } else {
            draw_text(MARGIN, y, error_text[err], draw_label_font());
        }
    }

    free(engine);
    ed_free(&ed);
    id_UnloadAll();

    return png != NULL && screen_save_png(png, scale) != 0 ? 1 : 0;
}
