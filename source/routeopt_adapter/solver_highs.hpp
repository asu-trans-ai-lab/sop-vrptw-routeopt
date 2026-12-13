/*
 * HiGHS adapter for RouteOpt's solver interface (SOLVER_TYPE 3).
 * Written for the second-order pricing study (2026); RouteOpt is GPL-3.0, so is this file.
 * It mirrors the Gurobi adapter (solver_grb.hpp/.cpp): same constants, same calling conventions
 * (Gurobi's sense characters, variable types, basis codes, status codes), backed by HiGHS's C++ API.
 */

#ifndef ROUTE_OPT_SOLVER_HIGHS_HPP
#define ROUTE_OPT_SOLVER_HIGHS_HPP
#include "solver_macro.hpp"
#include <vector>
#include <string>
#include <limits>
#include <unordered_map>
#include "Highs.h"

namespace RouteOpt {
#if SOLVER_TYPE == 3
    // Options that Gurobi keeps in an environment; a model copies them when it is made.
    struct HighsEnvWrap {
        int threads{1};
        int output_flag{0};
        double mip_gap{1e-4};
        double feas_tol{1e-6};
        double int_feas_tol{1e-6};
        double time_limit{std::numeric_limits<double>::infinity()};
        int method{-1};      // Gurobi codes: -1 automatic, 0 primal, 1 dual, 2 barrier
        int crossover{-1};   // -1 default, 0 off
    };

    // A model: the HiGHS object plus what Gurobi stores and HiGHS does not (senses, types, pending basis).
    struct HighsModelWrap {
        Highs highs;
        HighsEnvWrap opt;
        std::vector<char> sense;     // one per row: '<', '>', '='
        std::vector<char> vtype;     // one per column: 'C', 'B', 'I'
        std::unordered_map<int, std::pair<double, double> > saved_bounds; // bounds before a 'B' clipped them
        std::vector<int> pend_vbasis, pend_cbasis;  // Gurobi-coded basis waiting for the next solve
        bool has_pend_v{false}, has_pend_c{false};
        double cutoff{std::numeric_limits<double>::infinity()};
        int sense_obj{1};
        bool last_was_mip{false};
    };

    using SOLVERmodel = HighsModelWrap;
    using SOLVERenv = HighsEnvWrap;
    constexpr auto SOLVER_EQUAL = '=';
    constexpr auto SOLVER_GREATER_EQUAL = '>';
    constexpr auto SOLVER_LESS_EQUAL = '<';
    constexpr auto SOLVER_BINARY = 'B';
    constexpr auto SOLVER_INTEGER = 'I';
    constexpr auto SOLVER_CONTINUOUS = 'C';
    constexpr auto SOLVER_OPTIMAL = 2;
    constexpr auto SOLVER_SUBOPTIMAL = 13;
    constexpr auto SOLVER_NUMERIC = 12;
    constexpr auto SOLVER_MIP_INFEASIBLE = 3;
    constexpr auto SOLVER_INF_OR_UNBD = 4;
    constexpr auto SOLVER_UNBOUNDED = 5;
    constexpr auto SOLVER_PRIMAL_SIMPLEX = 0;
    constexpr auto SOLVER_DUAL_SIMPLEX = 1;
    constexpr auto SOLVER_BARRIER = 2;
    constexpr auto SOLVER_CROSSOVER_DOWN = 0;
    constexpr auto SOLVER_CROSSOVER_DEFAULT = -1;
    constexpr auto SOLVER_MAX_SENSE = -1;
    constexpr auto SOLVER_TIME_LIMIT = 9;
    constexpr auto SOLVER_INFINITY = 1e100;   // Gurobi's GRB_INFINITY; mapped to kHighsInf inside the adapter
#endif
}

#endif // ROUTE_OPT_SOLVER_HIGHS_HPP
