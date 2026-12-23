# Fixes to send upstream

Two of the workarounds in this folder's parent exist because of bugs in the projects ExecuTorch is built from. These are the fixes for the projects themselves, with the text of each pull request. Neither pull request is open yet; the branches are on the forks: [cpuinfo `arm-musl-getauxval`](https://github.com/F1-Mattew/cpuinfo/tree/arm-musl-getauxval) and [pytorch `musl-assert-fail`](https://github.com/F1-Mattew/pytorch/tree/musl-assert-fail).

| Patch | Goes to | Replaces here, once released |
|---|---|---|
| `cpuinfo-musl-getauxval.patch` | [pytorch/cpuinfo](https://github.com/pytorch/cpuinfo) | `core/src/ml/cpuinfo_musl.c` |
| `pytorch-musl-assert-fail.patch` | [pytorch/pytorch](https://github.com/pytorch/pytorch) | `executorch-musl-assert.patch` |

The second one goes to PyTorch, not to ExecuTorch: ExecuTorch's `runtime/core/portable_type/c10` must stay an exact copy of PyTorch's headers, and its CI checks that. The fix reaches ExecuTorch when it next syncs.

Written against cpuinfo `0d9e8c7` and PyTorch `16bfae6` (23 Dec 2026). To apply one: `git apply <patch>` at the root of a checkout.

## Pull request 1: pytorch/cpuinfo

**Title:** Use getauxval on 32-bit ARM Linux with musl

> On 32-bit ARM, `cpuinfo_arm_linux_hwcap_from_getauxval` calls `getauxval` only on glibc >= 2.16 and Android. Built against musl it returns false, `cpuinfo_arm_linux_init` ignores that result outside Android, and the hwcaps stay 0. On a CPU that the kernel reports as "CPU architecture: 7", cpuinfo then finds no VFP and no NEON.
>
> The visible effect is that XNNPACK refuses to start: `xnn_initialize` returns `xnn_status_unsupported_hardware`. I hit this running ExecuTorch, linked statically with musl, on a Kobo Libra Colour (Cortex-A53, 32-bit userspace).
>
> musl has `getauxval` but defines no macro to identify itself, so this checks for `<sys/auxv.h>` with `__has_include` when the libc is neither glibc nor Android's. The glibc and Android branches are unchanged. A compiler without `__has_include` keeps the old behaviour.
>
> **Test plan**
>
> A small program that calls `cpuinfo_initialize()` and prints the features, built for ARMv7 with `zig cc` 0.17.1 and run with `qemu-arm-static -cpu cortex-a7`:
>
> | libc | Before | After |
> |---|---|---|
> | musl | `neon=0 vfpv3=0 neon_fma=0` | `neon=1 vfpv3=1 neon_fma=1` |
> | glibc 2.19 target | `neon=1 vfpv3=1 neon_fma=1` | `neon=1 vfpv3=1 neon_fma=1` |
>
> End to end, an ExecuTorch program using the XNNPACK backend (static, ARMv7, musl), also under `qemu-arm-static -cpu cortex-a7`:
>
> - before: `Failed to initialize, XNNPACK status: 0x5`, and the backend is not available;
> - after: the model runs, and its output matches a separate C implementation (largest difference 2.3e-5).
>
> The fix and this description were prepared with an AI assistant.

[PR 470](https://github.com/pytorch/cpuinfo/pull/470) (open) also edits `hwcap.c`, for another reason. Whichever lands second may need a small rebase.

## Pull request 2: pytorch/pytorch

**Not before a maintainer agrees.** PyTorch closes pull requests that are not linked to an issue labelled `actionable`. [Issue 55865](https://github.com/pytorch/pytorch/issues/55865) reports this bug but is only `triaged` (23 Dec 2026). The first step is a comment there, asking for the label.

PyTorch's [AI policy](https://github.com/pytorch/pytorch/blob/main/AI_POLICY.md) also applies: open as a draft, write the "Summary" section yourself, and put the text below under "Agent details".

**Title:** Declare `__assert_fail` as musl does when building against musl

> In `NDEBUG` builds, `Macros.h` forward-declares `__assert_fail` with glibc's signature (`unsigned int line`, `noexcept`). musl declares it with `int line` and no `noexcept`, so a file that includes both this header and `<assert.h>` does not compile:
>
> ```
> Macros.h:578:5: error: exception specification in declaration does not match previous declaration
> ```
>
> This adds a branch with musl's declaration. musl defines no macro to identify itself, so the branch is taken on Linux when the libc is neither glibc nor Android's. The other branches are unchanged.
>
> Fixes #55865.
>
> **Test plan**
>
> Compiled a file that includes `Macros.h` and `<cassert>`, in both orders, with `-DNDEBUG`:
>
> | Compiler and target | Before | After |
> |---|---|---|
> | zig c++ 0.17.1, arm-linux-musleabihf | error | OK |
> | zig c++ 0.17.1, aarch64-linux-musl | error | OK |
> | g++, x86_64 with musl's headers | error | OK |
> | zig c++ 0.17.1, x86_64-linux-gnu | OK | OK |
> | zig c++ 0.17.1, arm-linux-gnueabihf | OK | OK |
