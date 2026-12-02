#ifndef FLUXION_ANSWER_BOXES_H
#define FLUXION_ANSWER_BOXES_H

#include "core/answer.h"
#include "render/layout.h"

/* an answer laid out in draw_font. NULL if out of memory, the caller keeps a */
box_t *ans_boxes(const ans_t *a);

#endif
