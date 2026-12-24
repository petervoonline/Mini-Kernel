/*
    File: debug.H
    Description: Logging that is compiled out unless KERNEL_VERBOSE is set.
*/

#ifndef _DEBUG_H_
#define _DEBUG_H_

#include "console.H"

#ifdef KERNEL_VERBOSE
#define KLOG(msg) Console::puts(msg)
#else
#define KLOG(msg) do { } while (0)
#endif

#endif
