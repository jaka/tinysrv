#ifndef _DEBUG_H
#define _DEBUG_H

void debug_location(const char *, int);
void debug_print(const char *, ...);

#ifdef DEBUG
#define DEBUG_PRINT debug_location(__FILE__, __LINE__), debug_print
#else
#define DEBUG_PRINT 1 ? (void)0 : debug_print
#endif

#endif
