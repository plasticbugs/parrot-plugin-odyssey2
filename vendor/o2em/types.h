#ifndef TYPES_H
#define TYPES_H

typedef unsigned char Byte;
typedef unsigned short ADDRESS;
#ifdef __O2EM_PICO__
#define MAXC 32		/* Parrot Cart (2026): app_data's paths, never set there, in 160 bytes and not 5 KB */
#else
#define MAXC 1024
#endif
#endif  /* TYPES_H */

