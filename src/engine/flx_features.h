#ifndef FLUXION_FLX_FEATURES_H
#define FLUXION_FLX_FEATURES_H

/* IF_<NAME>(...) is its arguments, or nothing when the build left that command out (make NO="volume"), NO_<NAME>(...) the other way round. for the lists that name commands: the menu, the editor, the usage text, the keypad */

#ifdef FLX_NO_SLOPE
#define IF_SLOPE(...)
#define NO_SLOPE(...) __VA_ARGS__
#else
#define IF_SLOPE(...) __VA_ARGS__
#define NO_SLOPE(...)
#endif
#ifdef FLX_NO_DIST
#define IF_DIST(...)
#define NO_DIST(...) __VA_ARGS__
#else
#define IF_DIST(...) __VA_ARGS__
#define NO_DIST(...)
#endif
#ifdef FLX_NO_MID
#define IF_MID(...)
#define NO_MID(...) __VA_ARGS__
#else
#define IF_MID(...) __VA_ARGS__
#define NO_MID(...)
#endif
#ifdef FLX_NO_PAR
#define IF_PAR(...)
#define NO_PAR(...) __VA_ARGS__
#else
#define IF_PAR(...) __VA_ARGS__
#define NO_PAR(...)
#endif
#ifdef FLX_NO_PERP
#define IF_PERP(...)
#define NO_PERP(...) __VA_ARGS__
#else
#define IF_PERP(...) __VA_ARGS__
#define NO_PERP(...)
#endif
#ifdef FLX_NO_FROMROOTS
#define IF_FROMROOTS(...)
#define NO_FROMROOTS(...) __VA_ARGS__
#else
#define IF_FROMROOTS(...) __VA_ARGS__
#define NO_FROMROOTS(...)
#endif
#ifdef FLX_NO_INVERSE
#define IF_INVERSE(...)
#define NO_INVERSE(...) __VA_ARGS__
#else
#define IF_INVERSE(...) __VA_ARGS__
#define NO_INVERSE(...)
#endif
#ifdef FLX_NO_APART
#define IF_APART(...)
#define NO_APART(...) __VA_ARGS__
#else
#define IF_APART(...) __VA_ARGS__
#define NO_APART(...)
#endif
#ifdef FLX_NO_DIVIDE
#define IF_DIVIDE(...)
#define NO_DIVIDE(...) __VA_ARGS__
#else
#define IF_DIVIDE(...) __VA_ARGS__
#define NO_DIVIDE(...)
#endif
#ifdef FLX_NO_DISCRIMINANT
#define IF_DISCRIMINANT(...)
#define NO_DISCRIMINANT(...) __VA_ARGS__
#else
#define IF_DISCRIMINANT(...) __VA_ARGS__
#define NO_DISCRIMINANT(...)
#endif
#ifdef FLX_NO_PARABOLA
#define IF_PARABOLA(...)
#define NO_PARABOLA(...) __VA_ARGS__
#else
#define IF_PARABOLA(...) __VA_ARGS__
#define NO_PARABOLA(...)
#endif
#ifdef FLX_NO_TRIANGLE
#define IF_TRIANGLE(...)
#define NO_TRIANGLE(...) __VA_ARGS__
#else
#define IF_TRIANGLE(...) __VA_ARGS__
#define NO_TRIANGLE(...)
#endif
#ifdef FLX_NO_AMPLITUDE
#define IF_AMPLITUDE(...)
#define NO_AMPLITUDE(...) __VA_ARGS__
#else
#define IF_AMPLITUDE(...) __VA_ARGS__
#define NO_AMPLITUDE(...)
#endif
#ifdef FLX_NO_PAND
#define IF_PAND(...)
#define NO_PAND(...) __VA_ARGS__
#else
#define IF_PAND(...) __VA_ARGS__
#define NO_PAND(...)
#endif
#ifdef FLX_NO_POR
#define IF_POR(...)
#define NO_POR(...) __VA_ARGS__
#else
#define IF_POR(...) __VA_ARGS__
#define NO_POR(...)
#endif
#ifdef FLX_NO_ELLIPSE
#define IF_ELLIPSE(...)
#define NO_ELLIPSE(...) __VA_ARGS__
#else
#define IF_ELLIPSE(...) __VA_ARGS__
#define NO_ELLIPSE(...)
#endif
#ifdef FLX_NO_HYPERBOLA
#define IF_HYPERBOLA(...)
#define NO_HYPERBOLA(...) __VA_ARGS__
#else
#define IF_HYPERBOLA(...) __VA_ARGS__
#define NO_HYPERBOLA(...)
#endif
#ifdef FLX_NO_PIECEWISE
#define IF_PIECEWISE(...)
#define NO_PIECEWISE(...) __VA_ARGS__
#else
#define IF_PIECEWISE(...) __VA_ARGS__
#define NO_PIECEWISE(...)
#endif
#ifdef FLX_NO_CIRCLE
#define IF_CIRCLE(...)
#define NO_CIRCLE(...) __VA_ARGS__
#else
#define IF_CIRCLE(...) __VA_ARGS__
#define NO_CIRCLE(...)
#endif
#ifdef FLX_NO_RECT
#define IF_RECT(...)
#define NO_RECT(...) __VA_ARGS__
#else
#define IF_RECT(...) __VA_ARGS__
#define NO_RECT(...)
#endif
#ifdef FLX_NO_SQUARE
#define IF_SQUARE(...)
#define NO_SQUARE(...) __VA_ARGS__
#else
#define IF_SQUARE(...) __VA_ARGS__
#define NO_SQUARE(...)
#endif
#ifdef FLX_NO_TRAP
#define IF_TRAP(...)
#define NO_TRAP(...) __VA_ARGS__
#else
#define IF_TRAP(...) __VA_ARGS__
#define NO_TRAP(...)
#endif
#ifdef FLX_NO_SPHERE
#define IF_SPHERE(...)
#define NO_SPHERE(...) __VA_ARGS__
#else
#define IF_SPHERE(...) __VA_ARGS__
#define NO_SPHERE(...)
#endif
#ifdef FLX_NO_CYL
#define IF_CYL(...)
#define NO_CYL(...) __VA_ARGS__
#else
#define IF_CYL(...) __VA_ARGS__
#define NO_CYL(...)
#endif
#ifdef FLX_NO_CONE
#define IF_CONE(...)
#define NO_CONE(...) __VA_ARGS__
#else
#define IF_CONE(...) __VA_ARGS__
#define NO_CONE(...)
#endif
#ifdef FLX_NO_CUBE
#define IF_CUBE(...)
#define NO_CUBE(...) __VA_ARGS__
#else
#define IF_CUBE(...) __VA_ARGS__
#define NO_CUBE(...)
#endif
#ifdef FLX_NO_BOX
#define IF_BOX(...)
#define NO_BOX(...) __VA_ARGS__
#else
#define IF_BOX(...) __VA_ARGS__
#define NO_BOX(...)
#endif
#ifdef FLX_NO_POLYGON
#define IF_POLYGON(...)
#define NO_POLYGON(...) __VA_ARGS__
#else
#define IF_POLYGON(...) __VA_ARGS__
#define NO_POLYGON(...)
#endif
#ifdef FLX_NO_RANGE
#define IF_RANGE(...)
#define NO_RANGE(...) __VA_ARGS__
#else
#define IF_RANGE(...) __VA_ARGS__
#define NO_RANGE(...)
#endif
#ifdef FLX_NO_TANGENT
#define IF_TANGENT(...)
#define NO_TANGENT(...) __VA_ARGS__
#else
#define IF_TANGENT(...) __VA_ARGS__
#define NO_TANGENT(...)
#endif
#ifdef FLX_NO_CRITICAL
#define IF_CRITICAL(...)
#define NO_CRITICAL(...) __VA_ARGS__
#else
#define IF_CRITICAL(...) __VA_ARGS__
#define NO_CRITICAL(...)
#endif
#ifdef FLX_NO_EXTREMA
#define IF_EXTREMA(...)
#define NO_EXTREMA(...) __VA_ARGS__
#else
#define IF_EXTREMA(...) __VA_ARGS__
#define NO_EXTREMA(...)
#endif
#ifdef FLX_NO_INFLECT
#define IF_INFLECT(...)
#define NO_INFLECT(...) __VA_ARGS__
#else
#define IF_INFLECT(...) __VA_ARGS__
#define NO_INFLECT(...)
#endif
#ifdef FLX_NO_IMPLICIT
#define IF_IMPLICIT(...)
#define NO_IMPLICIT(...) __VA_ARGS__
#else
#define IF_IMPLICIT(...) __VA_ARGS__
#define NO_IMPLICIT(...)
#endif
#ifdef FLX_NO_INCREASING
#define IF_INCREASING(...)
#define NO_INCREASING(...) __VA_ARGS__
#else
#define IF_INCREASING(...) __VA_ARGS__
#define NO_INCREASING(...)
#endif
#ifdef FLX_NO_TAYLOR
#define IF_TAYLOR(...)
#define NO_TAYLOR(...) __VA_ARGS__
#else
#define IF_TAYLOR(...) __VA_ARGS__
#define NO_TAYLOR(...)
#endif
#ifdef FLX_NO_NORMAL
#define IF_NORMAL(...)
#define NO_NORMAL(...) __VA_ARGS__
#else
#define IF_NORMAL(...) __VA_ARGS__
#define NO_NORMAL(...)
#endif
#ifdef FLX_NO_SUBST
#define IF_SUBST(...)
#define NO_SUBST(...) __VA_ARGS__
#else
#define IF_SUBST(...) __VA_ARGS__
#define NO_SUBST(...)
#endif
#ifdef FLX_NO_AVERAGE
#define IF_AVERAGE(...)
#define NO_AVERAGE(...) __VA_ARGS__
#else
#define IF_AVERAGE(...) __VA_ARGS__
#define NO_AVERAGE(...)
#endif
#ifdef FLX_NO_AREA
#define IF_AREA(...)
#define NO_AREA(...) __VA_ARGS__
#else
#define IF_AREA(...) __VA_ARGS__
#define NO_AREA(...)
#endif
#ifdef FLX_NO_MVT
#define IF_MVT(...)
#define NO_MVT(...) __VA_ARGS__
#else
#define IF_MVT(...) __VA_ARGS__
#define NO_MVT(...)
#endif
#ifdef FLX_NO_CONTINUOUS
#define IF_CONTINUOUS(...)
#define NO_CONTINUOUS(...) __VA_ARGS__
#else
#define IF_CONTINUOUS(...) __VA_ARGS__
#define NO_CONTINUOUS(...)
#endif
#ifdef FLX_NO_VOLUME
#define IF_VOLUME(...)
#define NO_VOLUME(...) __VA_ARGS__
#else
#define IF_VOLUME(...) __VA_ARGS__
#define NO_VOLUME(...)
#endif
#ifdef FLX_NO_ABSOLUTE
#define IF_ABSOLUTE(...)
#define NO_ABSOLUTE(...) __VA_ARGS__
#else
#define IF_ABSOLUTE(...) __VA_ARGS__
#define NO_ABSOLUTE(...)
#endif
#ifdef FLX_NO_INITIAL
#define IF_INITIAL(...)
#define NO_INITIAL(...) __VA_ARGS__
#else
#define IF_INITIAL(...) __VA_ARGS__
#define NO_INITIAL(...)
#endif
#ifdef FLX_NO_RIEMANN
#define IF_RIEMANN(...)
#define NO_RIEMANN(...) __VA_ARGS__
#else
#define IF_RIEMANN(...) __VA_ARGS__
#define NO_RIEMANN(...)
#endif
#ifdef FLX_NO_LINEAR
#define IF_LINEAR(...)
#define NO_LINEAR(...) __VA_ARGS__
#else
#define IF_LINEAR(...) __VA_ARGS__
#define NO_LINEAR(...)
#endif
#ifdef FLX_NO_NEWTON
#define IF_NEWTON(...)
#define NO_NEWTON(...) __VA_ARGS__
#else
#define IF_NEWTON(...) __VA_ARGS__
#define NO_NEWTON(...)
#endif
#ifdef FLX_NO_DEFINITION
#define IF_DEFINITION(...)
#define NO_DEFINITION(...) __VA_ARGS__
#else
#define IF_DEFINITION(...) __VA_ARGS__
#define NO_DEFINITION(...)
#endif
#ifdef FLX_NO_DELTA
#define IF_DELTA(...)
#define NO_DELTA(...) __VA_ARGS__
#else
#define IF_DELTA(...) __VA_ARGS__
#define NO_DELTA(...)
#endif
#ifdef FLX_NO_ARCLENGTH
#define IF_ARCLENGTH(...)
#define NO_ARCLENGTH(...) __VA_ARGS__
#else
#define IF_ARCLENGTH(...) __VA_ARGS__
#define NO_ARCLENGTH(...)
#endif
#ifdef FLX_NO_SURFACE
#define IF_SURFACE(...)
#define NO_SURFACE(...) __VA_ARGS__
#else
#define IF_SURFACE(...) __VA_ARGS__
#define NO_SURFACE(...)
#endif
#ifdef FLX_NO_TOINT
#define IF_TOINT(...)
#define NO_TOINT(...) __VA_ARGS__
#else
#define IF_TOINT(...) __VA_ARGS__
#define NO_TOINT(...)
#endif
#ifdef FLX_NO_TOSUM
#define IF_TOSUM(...)
#define NO_TOSUM(...) __VA_ARGS__
#else
#define IF_TOSUM(...) __VA_ARGS__
#define NO_TOSUM(...)
#endif
#ifdef FLX_NO_SUM
#define IF_SUM(...)
#define NO_SUM(...) __VA_ARGS__
#else
#define IF_SUM(...) __VA_ARGS__
#define NO_SUM(...)
#endif
#ifdef FLX_NO_PRODUCT
#define IF_PRODUCT(...)
#define NO_PRODUCT(...) __VA_ARGS__
#else
#define IF_PRODUCT(...) __VA_ARGS__
#define NO_PRODUCT(...)
#endif
#ifdef FLX_NO_RADIUS
#define IF_RADIUS(...)
#define NO_RADIUS(...) __VA_ARGS__
#else
#define IF_RADIUS(...) __VA_ARGS__
#define NO_RADIUS(...)
#endif
#ifdef FLX_NO_GIVEN
#define IF_GIVEN(...)
#define NO_GIVEN(...) __VA_ARGS__
#else
#define IF_GIVEN(...) __VA_ARGS__
#define NO_GIVEN(...)
#endif

#endif
