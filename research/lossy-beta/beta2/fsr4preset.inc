// beta2/fsr4preset.inc (2026-12-04)" for the beta, report-only).
// OptiScaler (fsr4/FSR4Presets.cpp, 11-18 and later) finds AMD's createModel(context, preset, ...) in an FSR 4 DLL through MSVC RTTI: the vtable of
// class ffxProvider_FSR4 (TypeDescriptor ".?AVffxProvider_FSR4@@" in writable data, CompleteObjectLocator signature 1 / self RVA in read-only data,
// the vtable entry before the first function = the locator), its LAST virtual function = dispatch (function chunks from .pdata), and in it exactly one
// "cmp <reg>, 4 / je / (<= 6 instructions) / call rel32"; the call target gets a detour that swaps in the preset chosen in OptiScaler's menu.
// The beta is built with clang / mingw (no MSVC RTTI), so this file builds that shape by hand. The beta calls fsr4CreateModelStub with the preset AMD's
// DLL would pick when its network sizes are set up; through OptiScaler's detour the stub records the preset OptiScaler passed on. REPORT ONLY: the beta
// keeps choosing its weights from the game's quality mode (AMD's own DLL gives the same picture for presets 0-4; 5 = Ultra Performance weights).
extern "C" volatile int32_t gFsr4PresetSeen;
volatile int32_t gFsr4PresetSeen = -1;
extern "C" uint64_t fsr4CreateModelStub(void* context, uint32_t preset, void* a3, void* a4);
extern "C" void* ffxp_vtbl[];
__asm__(
    ".section .text\n"
    ".globl fsr4CreateModelStub\n.p2align 4\n.def fsr4CreateModelStub; .scl 2; .type 32; .endef\n"
    "fsr4CreateModelStub:\n.seh_proc fsr4CreateModelStub\n.seh_endprologue\n"
    "    nopl 0x0(%rax,%rax,1)\n"            // 5-byte nop: room for OptiScaler's detour
    "    movl %edx, gFsr4PresetSeen(%rip)\n"
    "    xorl %eax, %eax\n    ret\n.seh_endproc\n"
    ".p2align 4\n.def ffxp_dummy; .scl 3; .type 32; .endef\n"
    "ffxp_dummy:\n.seh_proc ffxp_dummy\n.seh_endprologue\n    xorl %eax, %eax\n    ret\n.seh_endproc\n"
    ".p2align 4\n.def ffxp_dispatch; .scl 3; .type 32; .endef\n"
    "ffxp_dispatch:\n.seh_proc ffxp_dispatch\n    subq $40, %rsp\n.seh_stackalloc 40\n.seh_endprologue\n"
    "    cmpl $4, %edx\n    je 1f\n    xorl %r8d, %r8d\n    xorl %r9d, %r9d\n    call fsr4CreateModelStub\n1:\n    addq $40, %rsp\n    ret\n.seh_endproc\n"
    ".section .data\n.p2align 4\n"
    "ffxp_td:\n    .quad 0\n    .quad 0\n    .asciz \".?AVffxProvider_FSR4@@\"\n"
    ".section .rdata,\"dr\"\n.p2align 4\n"
    "ffxp_col:\n    .long 1\n    .long 0\n    .long 0\n    .rva ffxp_td\n    .rva ffxp_chd\n    .rva ffxp_col\n"
    ".p2align 3\nffxp_chd:\n    .long 0\n    .long 0\n    .long 0\n    .long 0\n"
    ".p2align 3\n    .quad ffxp_col\n.globl ffxp_vtbl\nffxp_vtbl:\n    .quad ffxp_dummy\n    .quad ffxp_dispatch\n    .quad 0\n"
    ".section .text\n");
static int amdPresetFor(uint32_t ow, uint32_t rw, bool natv, bool up) {      // what AMD's DLL asks for: 0 native, 1 Quality, 2 Balanced, 3 Performance, 5 Ultra Performance
    if (natv) return 0; if (up) return 5; float r = rw ? (float)ow / (float)rw : 2.f; return r < 1.6f ? 1 : r < 1.85f ? 2 : 3; }
static void fsr4PresetProbe(uint32_t ow, uint32_t rw, bool natv, bool up) {
    uint64_t (*volatile f)(void*, uint32_t, void*, void*) = fsr4CreateModelStub; (void)ffxp_vtbl[0]; f(nullptr, (uint32_t)amdPresetFor(ow, rw, natv, up), nullptr, nullptr); }
