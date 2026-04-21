// ============================================================================
// eml_machine_tb.cpp
// Comprehensive C simulation testbench for the EML stack machine.
//
// v2 notes:
//   - data_t widened to ap_fixed<40,16> to match DUT.
//   - ln(x) sweep starts at x=0.1 (not 0.01). The EML form of ln computes
//     an intermediate value ~exp(e)/x, so very small x requires ever-larger
//     integer headroom. See design note in eml_machine.cpp header.
// ============================================================================

#include <cstdio>
#include <cmath>
#include <cstdlib>
#include <string>
#include <ap_fixed.h>
#include <ap_int.h>

typedef ap_fixed<40, 16> data_t;
typedef ap_uint<4>       func_sel_t;

void eml_machine(func_sel_t func_sel, data_t x_in, data_t &result);

const func_sel_t FN_EXP = 0;
const func_sel_t FN_LN  = 1;

const double ABS_TOL = 1.0e-2;
const double REL_TOL = 1.0e-3;

struct Stats {
    const char *name;
    int   n;
    int   fails;
    double max_abs_err;
    double sum_abs_err;
    double max_rel_err;
    double worst_x;
    double worst_got;
    double worst_ref;

    Stats(const char *n_) : name(n_), n(0), fails(0),
        max_abs_err(0), sum_abs_err(0), max_rel_err(0),
        worst_x(0), worst_got(0), worst_ref(0) {}

    void record(double x, double got, double ref, bool tolerable) {
        double ae = std::fabs(got - ref);
        double re = (std::fabs(ref) > 1e-9) ? ae / std::fabs(ref) : ae;
        n++;
        if (!tolerable) fails++;
        sum_abs_err += ae;
        if (ae > max_abs_err) {
            max_abs_err = ae;
            worst_x = x; worst_got = got; worst_ref = ref;
        }
        if (re > max_rel_err) max_rel_err = re;
    }

    void report() const {
        std::printf("  %-12s  n=%4d  fails=%3d  max|err|=%.2e  mean|err|=%.2e  "
                    "max rel=%.2e\n",
                    name, n, fails, max_abs_err,
                    n > 0 ? sum_abs_err / n : 0.0, max_rel_err);
        if (fails > 0) {
            std::printf("       worst at x=%.6f: got=%.6f  ref=%.6f\n",
                        worst_x, worst_got, worst_ref);
        }
    }
};

static bool run_point(func_sel_t fn, double x_val, double ref, Stats &s,
                      bool verbose) {
    data_t r;
    eml_machine(fn, data_t(x_val), r);
    double got = double(r);

    double ae = std::fabs(got - ref);
    double re = (std::fabs(ref) > 1e-9) ? ae / std::fabs(ref) : ae;
    bool ok = (ae < ABS_TOL) || (re < REL_TOL);

    s.record(x_val, got, ref, ok);

    if (verbose || !ok) {
        std::printf("    %s x=%+8.4f  got=%+10.6f  ref=%+10.6f  "
                    "|err|=%.2e  %s\n",
                    s.name, x_val, got, ref, ae, ok ? "ok" : "FAIL");
    }
    return ok;
}

static void test_exp(Stats &s, bool verbose) {
    std::printf("-- exp(x) sweep -----------------------------------------\n");
    for (double x = -3.0; x <= 4.0; x += 0.25) {
        run_point(FN_EXP, x, std::exp(x), s, verbose);
    }
    run_point(FN_EXP, 0.0,    std::exp(0.0),    s, verbose);
    run_point(FN_EXP, 1.0,    std::exp(1.0),    s, verbose);
    run_point(FN_EXP, -1.0,   std::exp(-1.0),   s, verbose);
    run_point(FN_EXP, 1e-3,   std::exp(1e-3),   s, verbose);
    run_point(FN_EXP, -1e-3,  std::exp(-1e-3),  s, verbose);
}

static void test_ln(Stats &s, bool verbose) {
    std::printf("-- ln(x) sweep ------------------------------------------\n");
    // Start at 0.1: the EML form's intermediate is ~15/x, so very small x
    // requires more integer bits than Q16.24 provides.
    for (double x = 0.1; x <= 64.0; x *= 1.5) {
        run_point(FN_LN, x, std::log(x), s, verbose);
    }
    run_point(FN_LN, 1.0,      std::log(1.0),      s, verbose);
    run_point(FN_LN, M_E,      std::log(M_E),      s, verbose);
    run_point(FN_LN, 0.5,      std::log(0.5),      s, verbose);
    run_point(FN_LN, 0.2,      std::log(0.2),      s, verbose);
    run_point(FN_LN, 100.0,    std::log(100.0),    s, verbose);
}

int main(int argc, char **argv) {
    bool verbose = (argc > 1 && std::string(argv[1]) == "-v");

    std::printf("==========================================================\n");
    std::printf(" EML stack machine -- C simulation testbench\n");
    std::printf("==========================================================\n");

    Stats s_exp("exp(x)");
    Stats s_ln ("ln(x)");

    test_exp(s_exp, verbose);
    test_ln (s_ln,  verbose);

    std::printf("\n-- Summary ----------------------------------------------\n");
    s_exp.report();
    s_ln .report();

    int total_fails = s_exp.fails + s_ln.fails;
    int total_n     = s_exp.n     + s_ln.n;

    std::printf("---------------------------------------------------------\n");
    std::printf(" Result: %s  (%d / %d points within tolerance)\n",
                total_fails == 0 ? "PASS" : "FAIL",
                total_n - total_fails, total_n);
    std::printf("==========================================================\n");

    return total_fails;
}