/* Types.h -- fixed-size integer types */

#ifndef C99_TYPES_H
#define C99_TYPES_H

#include <stdint.h>

typedef uint8_t  u8;
typedef int8_t   s8;
typedef uint16_t u16;
typedef int16_t  s16;
typedef uint32_t u32;
typedef int32_t  s32;

#define NELEMS(a) (sizeof(a) / sizeof((a)[0]))

#endif /* C99_TYPES_H */
