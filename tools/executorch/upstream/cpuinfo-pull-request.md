## Problem

On 32-bit ARM Linux, cpuinfo reports no VFP and no NEON when it is built against musl, even if the CPU has them. XNNPACK then refuses to start (`xnn_status_unsupported_hardware`).

I hit this running ExecuTorch on a Kobo Libra Colour e-reader (Cortex-A53, 32-bit userspace, static musl binary).

## Cause

`cpuinfo_arm_linux_hwcap_from_getauxval()` only calls `getauxval()` on Android and on glibc >= 2.16. With musl it returns `false`, and the hwcaps stay 0. musl does provide `getauxval()`.

## Fix

When the libc is neither glibc nor Android's, use `getauxval()` if `<sys/auxv.h>` exists. This is checked with `__has_include`, because musl has no macro to identify itself.

Behavior on glibc, on Android and on ARM64 does not change.

## Testing

`isa-info` built for ARMv7 with musl (static, `zig cc` 0.17.1), run with `qemu-arm-static -cpu cortex-a7`:

| | Before | After |
|---|---|---|
| VFPv3 | no | yes |
| VFPv4 | no | yes |
| NEON | no | yes |
| NEON-FMA | no | yes |

- `init-test` and `get-current-test` pass on that ARMv7 musl build.
- `ctest` passes on x86-64 Linux (3 of 3 tests).
- On ARMv7 with glibc, the detected features are the same before and after.
- `clang-format` 13 (the version used in CI) reports nothing on the changed file.

I did not add a test: CI has no 32-bit ARM musl build that could run it.

I used an AI assistant to prepare this change.
