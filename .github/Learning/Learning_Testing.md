# !!!LEARNING!!!

# Orders

- Verify Wasm through the generated HTTP launcher and worker [2]
- Compare optimized queries with a plain enumerable [1]
- Check reader lifetime separately from query lifetime [1]

# Refinements

## Verify Wasm through the generated HTTP launcher and worker

Run the browser suite through `Test/Linux/Bin/app.sh` after the repository-local Wasm build, and verify the complete retained suite plus exactly one `wasm_main returns 0.` line. Check the dedicated worker and its effective environment, ordered console output and page responsiveness; a Node-only run does not establish browser behavior. Use isolated failing fixtures for first-failure `/D` behavior and exception-boundary diagnostics, then retain a passing normal suite. Re-run native Clang/GCC tests when shared platform files change and report only platforms actually exercised.

For a monorepo Wasm sweep, rebuild each requested project from its own directory with `vbuild -fbw`, then launch its `Bin/app.sh [port]` and open `/app.html`; the default port is 8888. Preserve the complete existing test selections, compare imported Vlpp release artifacts when downstream output is garbled, and wait for the full suite to complete before reporting success.

## Compare optimized queries with a plain enumerable

Hide the same source behind a forwarding enumerable and compare values, order and callback counts with the concrete collection. For binary operators, hide neither, either or both operands. Use a source that fails on a second reader or an extra advance to check single-pass copies and short-circuiting. A stateful selector distinguishes `Repeat(3)` from `Evaluate(true).Repeat(3)` even when both yield three items.

## Check reader lifetime separately from query lifetime

Interleave readers and retain the first current reference while another reader crosses a storage block. Count factory calls separately from coroutine resumes and frame destruction. Cover abandonment before the first read, partial reads, normal completion and repeated failure. Release the original query inside a scalar callback as well as before advancing a public reader. Check that `Evaluate(false)` preserves a factory marked evaluated through an erased owning pointer.
