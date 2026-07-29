/*
 * intmath.c - implementation of integer mathematical functions
 *
 * Copyright (C) 2002-2019 The EmuTOS development team
 *
 * This file is distributed under the GPL, version 2 or at your
 * option any later version.  See doc/license.txt for details.
 */

#include "emutos.h"
#include "intmath.h"


/*
 * Integer squareroot
 *  y=Isqrt(a) is equivalent to: y = (ULONG) (sqrtl( (double) a ) + 0.5);
 *
 * This uses the classic binary restoring (shift-and-subtract) method.
 * Unlike the previous Newton-Raphson implementation, it requires no
 * division: on a 68000, each 32-bit division is a slow library call,
 * and Newton-Raphson needed several of them per square root.
 */
ULONG Isqrt(ULONG a)
{
    ULONG root, bit, temp;

    root = 0;
    for (bit = 1UL << 30; bit; bit >>= 2)
    {
        temp = root + bit;
        root >>= 1;
        if (a >= temp)
        {
            a -= temp;
            root += bit;
        }
    }

    /*
     * 'root' is now the integer square root, rounded down, and 'a' is
     * the remainder.  Since (root+0.5)^2 == root^2 + root + 0.25, we
     * must round up iff the remainder is greater than 'root'.
     */
    if (a > root)
        root++;

    return root;
}
