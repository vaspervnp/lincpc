/* math.h - functions for float (the C++ compiler on the PC only: cc has no float). Angles are in
   radians. Six to seven digits are right, of pow with a fraction in y five to six. There is no
   NaN here: log(0) and log of what is below 0 are minus infinity, sqrt of what is below 0 is 0. */
#ifndef MATH_H
#define MATH_H
#define M_PI 3.14159265f
#define M_E 2.71828183f
float fabs(float x);
float sqrt(float x);
float floor(float x);                   /* the largest whole number that is not above x */
float ceil(float x);                    /* the smallest that is not below it */
float sin(float x);                     /* (from a million on a float says nothing of an angle: as of 0) */
float cos(float x);
float tan(float x);
float atan(float x);                    /* -pi/2 to pi/2 */
float atan2(float y, float x);          /* the angle of the point x, y: -pi to pi */
float exp(float x);
float log(float x);                     /* the natural logarithm */
float log10(float x);
float pow(float x, float y);
#endif
