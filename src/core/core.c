#include "core/core.h"
#include "core/history.h"
#include "core/host.h"
#include "core/names.h"

core_state_t core = { .running = &core.ed, .hist = -1, .menu_from = -1 };

unsigned core_gen;

bool core_init(void) {
    if(!ed_init(&core.ed))
        return false;
    names_init();
    ed_ans = last_answer;
    history_load();
    return true;
}

void core_shutdown(void) {
    history_save();
    names_save();
    history_clear();
    ed_free(&core.ed);
}

bool core_changed(void) {
    static unsigned last;
    bool changed = core_gen != last;

    last = core_gen;
    return changed;
}

void will_edit(bool typing) {
    if(!(typing && core.typing_run))
        ed_checkpoint(&core.ed);
    core.typing_run = typing;
}

void line_done(void) {
    will_edit(false);
    ed_clear(&core.ed);
}

/* the same with an answer model, laid out by the shell */
void push_ans(ans_t *a, const char *message, unsigned long ms) {
    ed_row_t *row = NULL;
    bool ok = host_answer(a, &row);

    ans_free(a);
    if(!ok && message == NULL)
        message = "no memory"; /* laying it out failed, an entry needs one or the other */
    history_add(ed_copy_line(core.running), row, message, ms);
}

void push_message(const char *message, unsigned long ms) {
    history_add(ed_copy_line(core.running), NULL, message, ms);
}
