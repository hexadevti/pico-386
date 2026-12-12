// version.h -- the firmware's version: the boot splash shows it, and the RP2350's binary_info
// carries it to the loader. tools/pml-app/package.ps1 -Version x.y.z rewrites the line below, so a
// release changes it in one place (a -DPICO386_VERSION=x.y.z on the command line still wins).
#pragma once

#ifndef PICO386_VERSION
#define PICO386_VERSION 0.4.2
#endif

#define PICO386_STR2(x) #x
#define PICO386_STR(x)  PICO386_STR2(x)
#define PICO386_VERSION_STR PICO386_STR(PICO386_VERSION)
