/*
 * cpuinfo_musl.c - lets XNNPACK start on the Kobo.
 *
 * cpuinfo (which XNNPACK asks for the CPU features) reads them with
 * getauxval(AT_HWCAP) only when built against glibc >= 2.16
 * (src/arm/linux/hwcap.c). Built against musl, as our static Kobo binaries
 * are, it reads nothing, finds no VFP and no NEON in an "ARMv7" processor,
 * and XNNPACK refuses to start: "Failed to initialize, XNNPACK status: 0x5"
 * (unsupported hardware), seen on the Libra Colour on 22 Dec 2026.
 *
 * musl has getauxval. This file defines cpuinfo's function, so the linker
 * takes it instead of the library's. Linked only into ML=executorch builds.
 */
#include <stdbool.h>
#include <stdint.h>
#include <sys/auxv.h>

bool cpuinfo_arm_linux_hwcap_from_getauxval(uint64_t hwcap[static 1], uint64_t hwcap2[static 1]);

bool cpuinfo_arm_linux_hwcap_from_getauxval(uint64_t hwcap[static 1], uint64_t hwcap2[static 1])
{
	*hwcap  = (uint64_t) getauxval(AT_HWCAP);
	*hwcap2 = (uint64_t) getauxval(AT_HWCAP2);
	return true;
}
