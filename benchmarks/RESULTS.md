# Native performance baseline and results

Method: `benchmarks/run_benchmarks.py` builds each `.sym` benchmark with
`symc` and the equivalent C program with `cc -O2` / `cc -O3`, runs
3 warm-ups and 30 measured runs per binary (execution time only, no
compile time), and checks all three outputs agree. `perf` is not
available on this machine, so profiling below is from `objdump`
disassembly of the generated executables. Times are medians in ms on
this machine; ratios and percentages move with machine load.

## Baseline (before this task, same harness)

| benchmark | sym median | C -O2 median | sym/C-O2 |
|---|---:|---:|---:|
| fib(32) | 45.645 | 6.203 | 7.36x |
| loop_sum 20M | 114.699 | 30.366 | 3.78x |
| arithmetic 2M | 19.680 | 3.652 | 5.39x |
| local_access 5M | 63.741 | 11.698 | 5.45x |
| frequent_calls 2M | 29.321 | 3.534 | 8.30x |
| captures 0.5M | 4.667 | 1.267 | 3.68x |

## Bottlenecks found in the generated code

1. Every call preserved every caller-saved register used anywhere in
   the caller (in `fib`: an unconditional `push %rcx` and stores of
   XMM0-XMM4 around each call), regardless of whether the value was
   live across that call.
2. Every register-classified floating argument was staged through the
   stack (`sub`/`movsd` store/`add`/`sub`/`movsd` load) even for a
   single argument, and every function entry staged parameter
   registers through the stack the same way.
3. The return value was always parked in a stack slot across the
   restore sequence, even when neither the destination nor the
   return register was among the preserved registers.
4. Loop/if conditions materialized the compare result as 0.0/1.0
   (`xor`/`setcc`/`movzx`/`cvtsi2sd`, then `xorps`/`ucomisd` against
   zero and `jne`) on every iteration.
5. Latent bug exposed by (1): with an empty preserved set the call
   teardown restored only the outgoing stack-argument area, not the
   staging area, unbalancing `rsp` (segfaulted on `pow(2, 10)`).

## Changes

- `src/x86_abi.c`: physical-register liveness over the machine IR
  computes, per call site, the caller-saved registers live after that
  call (destination excluded); only those are preserved. A single
  register-classified floating argument is moved directly; with no
  integer register arguments the `rsp` add/sub pair around the
  floating moves is skipped; the return value is parked only when the
  destination or return register is itself preserved. Parameter
  entry moves use a direct acyclic parallel-move sequence when every
  parameter is register-classified. Fixed the empty-preserved-set
  teardown imbalance. The ABI validator recomputes the same per-call
  sets from the lowered module (skipping ABI-generated and
  capture-walk instructions) and rebuilds setup/teardown exactly.
- `src/x86_select.c`: `CMP -> ITOF -> BRANCH` fusion. When the three
  are consecutive, all operands are registers, and the converted
  value is dead after the branch, the branch jumps directly on the
  compare flags with the same condition codes the `setcc` used, so
  NaN/unordered behaviour is unchanged and the conversion and the
  compare-against-zero disappear.

## Results (after)

| benchmark | sym median | was | change | C -O2 median | sym/C-O2 |
|---|---:|---:|---:|---:|---:|
| fib(32) | 26.529 | 45.645 | -41.9% | 4.750 | 5.59x |
| loop_sum 20M | 87.427 | 114.699 | -23.8% | 29.605 | 2.95x |
| arithmetic 2M | 19.442 | 19.680 | -1.2% (noise) | 3.593 | 5.41x |
| local_access 5M | 60.090 | 63.741 | -5.7% | 10.628 | 5.65x |
| frequent_calls 2M | 20.361 | 29.321 | -30.6% | 3.407 | 5.98x |
| captures 0.5M | 3.651 | 4.667 | -21.8% | 1.218 | 3.00x |

Call-heavy benchmarks improved 22-42%. The remaining per-call cost in
`fib` is one preserved store/restore plus the static-link moves.
Arithmetic/local-access loops have no calls; their time is dominated
by `movsd` copy chains from the two-address selection and promotion
moves, which the branch fusion only partially addresses. C -O3 fib
(0.715 ms) is not a like-for-like comparison: GCC transforms the
recursion heavily at -O3.

## Remaining bottlenecks / next steps

- Register-copy chains in straight-line arithmetic (two-address
  instructions plus promotion MOVs): better coalescing or
  copy-aware allocation would help; measure first.
- `int` type and full mem2reg/SSA rename are separate architectural
  tasks (excluded here by design).
- Tail calls: `fib`'s frame setup/teardown runs on every call.
