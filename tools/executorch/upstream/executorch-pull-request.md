### Summary

When XNNPACK cannot start, ExecuTorch logs a number:

```
Failed to initialize, XNNPACK status: 0x5
```

I got this while running ExecuTorch on a Kobo e-reader (32-bit ARM, musl). To know what it meant, I had to look up the enum in `xnnpack.h`. The next message, "Backend XnnpackBackend is not available", does not give the reason either.

`XNNCompiler` and `XNNExecutor` already log the status name with `xnn_status_to_string()`. This does the same for backend initialization and workspace creation. I left out three profiler messages that also log a number, because the profiler is a separate build target.

This change was prepared with Claude Code.

### Test plan

I ran a model on a build where XNNPACK does not detect NEON (static ARMv7 musl binary, `qemu-arm-static -cpu cortex-a7`).

Before:

```
XNNPACKBackend.cpp:56] Failed to initialize, XNNPACK status: 0x5
```

After:

```
XNNPACKBackend.cpp:57] Failed to initialize, XNNPACK status: xnn_status_unsupported_hardware
```

The workspace message uses the same function. I compiled it but did not trigger that failure.

I did not add a test: these messages only appear when XNNPACK itself fails to start, and the existing tests have no way to force that.

The XNNPACK runtime tests pass on x86-64 Linux (`backends_xnnpack_test`: 32 passed, 1 skipped):

```
cmake --build cmake-out --target backends_xnnpack_test
cmake-out/backends/xnnpack/test/backends_xnnpack_test
```

`lintrunner` reports no issues on the changed files.
