/* The BT3_TEST_* variables (a copy that lies about a result, claims other data, makes up a desync ...) exist only in a
   program built with BT3_TESTING=1 (port/tools/undefined.py). Elsewhere they are not even looked at: package.py refuses
   to pack a program that has them. */
#ifndef PORT_TEST_H
#define PORT_TEST_H
#ifdef BT3_TESTING
#include <stdlib.h>
#define Port_TestEnv(name) getenv(name)
#else
#define Port_TestEnv(name) ((const char *)0)
#endif
#endif
