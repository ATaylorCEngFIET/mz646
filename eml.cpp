// ============================================================================
// eml_machine.cpp
// Vitis HLS implementation of an EML stack machine.
//
// Computes elementary functions via an RPN program of tokens over the single
// operator eml(x, y) = exp(x) - ln(y), per Odrzywolek (arXiv:2603.21852).
//
// Target: Vitis Unified IDE 2025.x, AMD/Xilinx 7-series and later.
//
// v4 fix: widen data_t from Q8.24 to Q16.24 (40 bits total). The EML form of
//         ln(x) produces an intermediate value exp(e)/x that requires ~11
//         integer bits of headroom for small x. Q8.24 was overflowing at
//         ln(0.01); Q16.24 comfortably covers x in [0.01, 100].
// ============================================================================

#include <ap_int.h>
#include <ap_fixed.h>
#include <hls_math.h>
#include <hls_stream.h>
#include <cassert>

// ---------- Datatypes -------------------------------------------------------
// Q16.24 fixed-point. Total 40 bits: 16 integer (incl. sign) + 24 fractional.
// Range ~[-32768, +32767], resolution ~6e-8.
// Headroom analysis for supported functions:
//   exp(x):  single eml, intermediates up to ~exp(max_input).
//   ln(x) :  EML form intermediates up to exp(e)/x ~= 15.15/x. For x >= 0.01
//            this peaks at ~1515, well within 16-bit integer range.
// Extend if your RPN programs have deeper EML trees (tree depth >= 4).
typedef ap_fixed<40, 16>  data_t;

typedef ap_uint<2>  opcode_t;
typedef ap_uint<8>  pc_t;
typedef ap_uint<4>  func_sel_t;
typedef ap_uint<5>  sp_t;

// Opcodes as plain ints for use as switch-case labels.
#define OP_PUSH_ONE  0
#define OP_PUSH_X    1
#define OP_EXEC_EML  2
#define OP_HALT      3

const int STACK_DEPTH = 16;
const int ROM_DEPTH   = 64;

// ---------- Program ROM -----------------------------------------------------
static const opcode_t program_rom[ROM_DEPTH] = {
    // addr 0:  exp(x)  = x 1 E H
    OP_PUSH_X, OP_PUSH_ONE, OP_EXEC_EML, OP_HALT,
    // addr 4:  ln(x)   = 1 1 x E 1 E E H
    OP_PUSH_ONE, OP_PUSH_ONE, OP_PUSH_X, OP_EXEC_EML,
    OP_PUSH_ONE, OP_EXEC_EML, OP_EXEC_EML, OP_HALT,
    0
};

static const pc_t entry_points[16] = {
    0,   // func 0: exp
    4,   // func 1: ln
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

// ---------- The eml primitive ----------------------------------------------
static inline data_t eml_op(data_t a, data_t b) {
#pragma HLS INLINE
    data_t ea = hls::exp(a);
    data_t lb = hls::log(b);
    return ea - lb;
}

// ---------- Top-level function ---------------------------------------------
void eml_machine(
    func_sel_t  func_sel,
    data_t      x_in,
    data_t     &result
) {
#pragma HLS INTERFACE s_axilite port=func_sel  bundle=ctrl
#pragma HLS INTERFACE s_axilite port=x_in      bundle=ctrl
#pragma HLS INTERFACE s_axilite port=result    bundle=ctrl
#pragma HLS INTERFACE s_axilite port=return    bundle=ctrl

    data_t stack[STACK_DEPTH];
#pragma HLS ARRAY_PARTITION variable=stack type=complete

#pragma HLS ALLOCATION function instances=hls::exp limit=1
#pragma HLS ALLOCATION function instances=hls::log limit=1

    sp_t sp = 0;
    pc_t pc = entry_points[func_sel];
    bool halted = false;

    exec_loop: while (!halted) {
#pragma HLS LOOP_TRIPCOUNT min=4 max=32 avg=12
#pragma HLS PIPELINE II=1

        unsigned int tok = (unsigned int) program_rom[pc];
        pc = pc + 1;

        switch (tok) {
            case OP_PUSH_ONE:
                stack[sp] = data_t(1);
                sp = sp + 1;
                break;

            case OP_PUSH_X:
                stack[sp] = x_in;
                sp = sp + 1;
                break;

            case OP_EXEC_EML: {
                // eml(x, y) = exp(x) - ln(y). Pop 2, push 1.
                data_t y = stack[sp - 1];
                data_t x = stack[sp - 2];
                stack[sp - 2] = eml_op(x, y);
                sp = sp - 1;
                break;
            }

            case OP_HALT:
            default:
                halted = true;
                break;
        }
    }

    // Well-formed programs leave exactly one value on the stack.
    assert(sp == 1);

    result = stack[sp - 1];
}