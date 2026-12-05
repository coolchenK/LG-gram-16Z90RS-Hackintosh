// SPDX-License-Identifier: BSD-3-Clause
// kmod_info.c — kext module info for plain clang + MacKernelSDK builds.

#include <mach/mach_types.h>

#ifndef KEXT_BUNDLE_ID
#define KEXT_BUNDLE_ID com.lggram.LGGramFan
#endif
#ifndef KEXT_VERSION
#define KEXT_VERSION "0.2.0"
#endif

extern kern_return_t _start(kmod_info_t *ki, void *data);
extern kern_return_t _stop(kmod_info_t *ki, void *data);

// Double-expand KEXT_BUNDLE_ID before KMOD_EXPLICIT_DECL stringifies its first argument.
#define LGFAN_KMOD_DECL(id, ver, start, stop) KMOD_EXPLICIT_DECL(id, ver, start, stop)

__attribute__((visibility("default")))
LGFAN_KMOD_DECL(KEXT_BUNDLE_ID, KEXT_VERSION, _start, _stop)

__private_extern__ kmod_start_func_t *_realmain = 0;
__private_extern__ kmod_stop_func_t  *_antimain = 0;
__private_extern__ int _kext_apple_cc = __APPLE_CC__;
