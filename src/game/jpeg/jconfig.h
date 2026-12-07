/* Road Rash's IJG 6 configuration; see PORTING.md for binary evidence. */
#ifndef RR95_JCONFIG_H
#define RR95_JCONFIG_H

#define HAVE_PROTOTYPES
#define HAVE_UNSIGNED_CHAR
#define HAVE_UNSIGNED_SHORT
#define HAVE_STDDEF_H
#define HAVE_STDLIB_H
#define HAVE_BOOLEAN
#define MULTIPLIER short

#define jdiv_round_up CeilDivide
#define jround_up AlignUp
#define jcopy_sample_rows CopyMemoryBlocks
#define jzero_far ClearMemoryBlock

typedef unsigned char boolean;

#endif
