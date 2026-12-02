#ifndef FLUXION_CHARS_H
#define FLUXION_CHARS_H

/*
    characters that aren't plain ASCII. they go in BOX_TEXT strings like any other
    character, and the font layer (calculator or PC) decides how to draw them.
*/
#define CH_PI       '\x01'
#define CH_THETA    '\x02'
#define CH_MINUS    '\x03'      /* a real minus, wider than a hyphen */
#define CH_CDOT     '\x04'      /* multiplication dot, only between two numbers */
#define CH_EULER    '\x05'      /* the constant e, bold so it isn't the variable e */
#define CH_IMAG     '\x06'      /* the constant i, bold so it isn't the variable i */
#define CH_INF      '\x13'
#define CH_INTEGRAL '\x19'
#define CH_FUNC     '\x1A'      /* curly f, f as a function. the bitmap fonts draw a plain f */
#define CH_ARROW    '\x15'      /* x->a under a lim. the same glyph as the editor's sto-> */

#endif
