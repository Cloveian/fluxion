#include "core/host.h"

#include "app.h"
#include "platform/clipboard.h"
#include "platform/store.h"
#include "render/ast_boxes.h"

bool host_store_save(const char *slot, const void *data, size_t n) { return store_save(slot, data, n); }

size_t host_store_load(const char *slot, void *buf, size_t max) { return store_load(slot, buf, max); }

void host_clipboard_put(const char *text) { clipboard_put(text); }

char *host_clipboard_get(void) { return clipboard_get(); }

void host_decimal(bool on) { layout_decimal(on); }

void host_busy_start(void) { busy_start(); }
