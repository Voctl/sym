# sym x86-64 backend

The backend so far is a target model, a machine IR, and instruction
selection. It deliberately stops before emitting bytes: there is no
encoder, no assembler output, and no linker-facing ELF material yet,
so everything described here can be inspected and validated as data
structures. The target is x86-64 System V AMD64 on Linux ELF, and the
register descriptions carry the calling-convention facts that later
stages need: argument register order for integer and xmm classes,
which registers the caller saves, which ones a function must preserve
for its caller, and which registers the frame machinery owns outright.
Rsp and rbp are reserved in the allocatable pool; rbp becomes the
frame pointer, and rsp is never assigned to a
value by the allocator.

Abstract allocation pool ids and physical registers are kept apart
on purpose. A caller describes a pool of abstract registers with
kinds, provides a map from those ids to x86 registers, and the
resolver produces a concrete pool whose ids are the x86 register
enum values, ready to hand to the existing allocator and rewrite
passes. The map is checked strictly: every abstract id needs exactly
one mapping, no two abstracts may share a physical register, reserved
registers are refused, and the physical class and width must match
the abstract kind, so an integer value can never land in an xmm
register through a configuration mistake. A default map exists for
the common case and assigns integer values to rcx, rsi, rdi, r8 to
r11, rbx and r12 to r15, and floating values to xmm1 through xmm15.
Rax, rdx and xmm0 are left out of the default map because selection
uses them implicitly for division and returns, and keeping them out
of the allocator's hands by default means the common case never has
to negotiate with implicit operands. Custom maps may include them;
selection then checks for conflicts explicitly and refuses rather
than clobbering.

Machine IR is a separate representation from both MIR and allocated
MIR, because the two-address nature of x86 instructions, implicit
operands like the rax/rdx pair for division, and RBP-relative memory
operands simply do not fit the allocated operand shape. Each operand
names a physical register with a width, an immediate, a memory
location with a base register, scale, displacement and the identity
of the stack slot it came from, or a block label. Instructions carry
their source locations and the virtual register and allocated opcode
they were selected from, so a machine instruction can always be traced
back through the pipeline. The validator checks block structure and
terminators, successor and predecessor consistency, operand widths
and classes, branch targets, and the basic shape of calls, and the
selection pass validates its own output before returning it.

Selection itself is mostly mechanical once the allocated operands
are in hand, with three places that need real care. First, x86
arithmetic is two-address: the destination is also the first source,
so a move into the destination comes first, and when that move would
destroy the second source because all three happen to share a
register assignment, selection saves the second source into a scratch
register, or exchanges destination and first source when the first
source dies at this instruction, which leaves the exchanged register
holding exactly the second source's value. Second, division is not a
single instruction with free operands: the dividend must be in rax,
the sign extension in rdx via cqo, and the divisor must be in neither,
so selection moves operands into place and refuses the whole module
if rax or rdx holds an unrelated live value, rather than silently
destroying it. Third, comparisons produce 0 or 1, not flags alone:
cmp or ucomisd sets flags, a setcc writes the low byte of a zeroed
register, and movzx widens it, with signed setcc for integer compares
and the unsigned-style conditions for floating compares, which are
correct because MIR values are always finite by construction.
Logical and, or and not are normalized the same way, since MIR
semantics are value-based rather than bitwise. Floating arithmetic
uses the scalar SSE2 forms, conversions use cvttsd2si and cvtsi2sd,
and pow has no native instruction at all, so it becomes an explicit
helper call named pow whose argument and result register moves are
left to the ABI lowering stage; nothing in the machine IR pretends
otherwise. Constant floats are carried as immediate operands for now;
materializing them from a constant pool is an encoding-stage concern.
Calls likewise carry their target, their argument operands and their
result register as metadata only. Moving arguments into the System V
argument registers and reading results back out of rax or xmm0 is
deliberately not done here.

Stack frames are laid out per machine function after selection, and
the layout is deliberately plain: rbp points at the saved rbp, saved
callee-saved registers sit below it in encoding order, and local
variable slots, then spill slots in ascending id order, then any
temporary slots follow below them, each at its own alignment with a
unique negative offset and no overlap. Spill slots keep the identity
the allocator gave them, so a reload in the machine code can be
traced back to the virtual register it materializes. Frame size is
padded so that rsp is sixteen-byte aligned at call sites, counting
the return address the caller pushed, the saved rbp, the saved
registers, and the local area; the red zone is not used. The
prologue is explicit machine instructions at the head of the entry
block: push rbp, move rbp to rsp, push each used callee-saved
register once, and subtract the local area from rsp when there is
one. Every return path gets its own equivalent epilogue immediately
before the ret rather than sharing a common exit block, which keeps
each return's context obvious: add the local area back to rsp, pop
the saved registers in reverse order, and pop rbp. Selection has
already moved the return value into rax or xmm0 before the epilogue,
so restoring registers cannot disturb the result, including when the
value happened to live in a callee-saved register. Frame sizes that
do not fit the immediate form of the prologue subtraction are refused
instead of being approximated. A frame validator rechecks the whole
arrangement from scratch: offsets are unique, aligned, in bounds and
below the saved area, the total size keeps the alignment promise,
the prologue and every epilogue match the recorded layout exactly,
and every RBP-relative operand names a slot the layout assigned.
