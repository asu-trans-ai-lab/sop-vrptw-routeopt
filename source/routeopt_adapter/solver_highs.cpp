/*
 * HiGHS adapter for RouteOpt's solver interface (SOLVER_TYPE 3). GPL-3.0, like RouteOpt.
 * Conventions kept from the Gurobi adapter:
 *  - row senses '<', '>', '='; rhs read and written through the sense;
 *  - duals and reduced costs: HiGHS's row_dual and col_dual have Gurobi's signs (d obj / d rhs; c - A^T pi);
 *  - basis codes: variables 0 basic, -1 at lower, -2 at upper, -3 superbasic; constraints 0 basic, -1 nonbasic;
 *  - status codes: 2 optimal, 3 infeasible, 4 infeasible or unbounded, 5 unbounded, 9 time limit, 12 numeric;
 *  - SOLVER_INFINITY (1e100) maps to kHighsInf.
 * Gurobi applies changes lazily at update or optimize; HiGHS applies them at once, so updateModel is a no-op.
 * There is no solution pool: the pool holds at most the incumbent of the last MIP.
 */

#include "solver.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace RouteOpt {
#if SOLVER_TYPE == 3
    namespace {
        inline double toH(double v) {
            if (v >= 1e30) return kHighsInf;
            if (v <= -1e30) return -kHighsInf;
            return v;
        }

        inline double fromH(double v) {
            if (v >= kHighsInf) return SOLVER_INFINITY;
            if (v <= -kHighsInf) return -SOLVER_INFINITY;
            return v;
        }

        inline void rowBounds(char sense, double rhs, double &lo, double &up) {
            rhs = toH(rhs);
            if (sense == '<') {
                lo = -kHighsInf;
                up = rhs;
            } else if (sense == '>') {
                lo = rhs;
                up = kHighsInf;
            } else {
                lo = rhs;
                up = rhs;
            }
        }

        inline int ok(HighsStatus s) { return s == HighsStatus::kError ? 1 : 0; }

        void applyOptions(HighsModelWrap &m) {
            auto &h = m.highs;
            h.setOptionValue("output_flag", m.opt.output_flag != 0);
            h.setOptionValue("threads", 1);
            h.setOptionValue("mip_rel_gap", m.opt.mip_gap);
            h.setOptionValue("primal_feasibility_tolerance", m.opt.feas_tol);
            h.setOptionValue("mip_feasibility_tolerance", m.opt.int_feas_tol);
            if (std::isfinite(m.opt.time_limit)) h.setOptionValue("time_limit", m.opt.time_limit);
            else h.setOptionValue("time_limit", kHighsInf);
        }

        void applyPendingBasis(HighsModelWrap &m) {
            if (!m.has_pend_v && !m.has_pend_c) return;
            auto &h = m.highs;
            HighsInt nc = h.getNumCol(), nr = h.getNumRow();
            HighsBasis b = h.getBasis();
            if (!b.valid || (HighsInt) b.col_status.size() != nc || (HighsInt) b.row_status.size() != nr) {
                b.col_status.assign(nc, HighsBasisStatus::kLower);
                b.row_status.assign(nr, HighsBasisStatus::kBasic);
            }
            if (m.has_pend_v && (HighsInt) m.pend_vbasis.size() == nc) {
                for (HighsInt j = 0; j < nc; ++j) {
                    int v = m.pend_vbasis[j];
                    b.col_status[j] = v == 0 ? HighsBasisStatus::kBasic
                                             : v == -2 ? HighsBasisStatus::kUpper
                                                       : v == -3 ? HighsBasisStatus::kZero
                                                                 : HighsBasisStatus::kLower;
                }
            }
            if (m.has_pend_c && (HighsInt) m.pend_cbasis.size() == nr) {
                for (HighsInt i = 0; i < nr; ++i) {
                    if (m.pend_cbasis[i] == 0) b.row_status[i] = HighsBasisStatus::kBasic;
                    else b.row_status[i] = m.sense[i] == '<' ? HighsBasisStatus::kUpper : HighsBasisStatus::kLower;
                }
            }
            b.valid = true;
            HighsInt nbasic = 0;
            for (auto s: b.col_status) nbasic += s == HighsBasisStatus::kBasic;
            for (auto s: b.row_status) nbasic += s == HighsBasisStatus::kBasic;
            if (nbasic == nr) h.setBasis(b); // a basis with the wrong count is dropped; HiGHS then starts afresh
            m.has_pend_v = m.has_pend_c = false;
            m.pend_vbasis.clear();
            m.pend_cbasis.clear();
        }

        int runLp(HighsModelWrap &m, int method) {
            auto &h = m.highs;
            applyOptions(m);
            applyPendingBasis(m);
            bool any_int = std::any_of(m.vtype.begin(), m.vtype.end(), [](char c) { return c != 'C'; });
            if (any_int) {
                // an LP solve of a model that still has integer columns: relax them for this solve
                std::vector<HighsVarType> cont(h.getNumCol(), HighsVarType::kContinuous);
                if (!cont.empty()) h.changeColsIntegrality(0, (HighsInt) cont.size() - 1, cont.data());
            }
            h.setOptionValue("presolve", "off");
            h.setOptionValue("solver", method == 2 ? "ipm" : "simplex");
            h.setOptionValue("simplex_strategy", method == 0 ? 4 : 1);
            h.setOptionValue("run_crossover", m.opt.crossover == 0 ? "off" : "on");
            h.setOptionValue("objective_bound", kHighsInf);
            auto st = h.run();
            if (any_int) {
                std::vector<HighsVarType> t(h.getNumCol());
                for (size_t j = 0; j < t.size(); ++j)
                    t[j] = m.vtype[j] == 'C' ? HighsVarType::kContinuous : HighsVarType::kInteger;
                if (!t.empty()) h.changeColsIntegrality(0, (HighsInt) t.size() - 1, t.data());
            }
            m.last_was_mip = false;
            return st == HighsStatus::kError ? 1 : 0;
        }

        void eraseByMask(std::vector<char> &v, const std::vector<HighsInt> &mask) {
            std::vector<char> out;
            out.reserve(v.size());
            for (size_t k = 0; k < v.size(); ++k) if (!mask[k]) out.push_back(v[k]);
            v.swap(out);
        }

        void setTypes(HighsModelWrap &m, int first, int len, const char *types) {
            auto &h = m.highs;
            const auto &lp = h.getLp();
            for (int k = 0; k < len; ++k) {
                int j = first + k;
                char t = types ? types[k] : 'C';
                if (t == 'B') {
                    if (!m.saved_bounds.count(j)) m.saved_bounds[j] = {lp.col_lower_[j], lp.col_upper_[j]};
                    double lo = std::max(0.0, lp.col_lower_[j]), up = std::min(1.0, lp.col_upper_[j]);
                    h.changeColBounds(j, lo, up);
                } else if (m.vtype[j] == 'B' && m.saved_bounds.count(j)) {
                    auto b = m.saved_bounds[j];
                    h.changeColBounds(j, b.first, b.second);
                    m.saved_bounds.erase(j);
                }
                m.vtype[j] = t;
                h.changeColIntegrality(j, t == 'C' ? HighsVarType::kContinuous : HighsVarType::kInteger);
            }
        }

        int addColsImpl(HighsModelWrap &m, int numvars, size_t numnz, const std::vector<HighsInt> &beg,
                        const int *vind, const double *vval, const double *obj, const double *lb,
                        const double *ub, const char *vtype) {
            if (numvars <= 0) return 0;
            std::vector<double> c(numvars, 0.0), lo(numvars, 0.0), up(numvars, kHighsInf);
            for (int k = 0; k < numvars; ++k) {
                if (obj) c[k] = obj[k];
                if (lb) lo[k] = toH(lb[k]);
                if (ub) up[k] = toH(ub[k]);
            }
            std::vector<HighsInt> idx(vind ? vind : (int *) nullptr, vind ? vind + numnz : (int *) nullptr);
            int first = m.highs.getNumCol();
            auto st = m.highs.addCols(numvars, c.data(), lo.data(), up.data(), (HighsInt) numnz,
                                      numnz ? beg.data() : nullptr, numnz ? idx.data() : nullptr,
                                      numnz ? vval : nullptr);
            if (st == HighsStatus::kError) return 1;
            m.vtype.resize(first + numvars, 'C');
            if (vtype) setTypes(m, first, numvars, vtype);
            return 0;
        }

        int addRowsImpl(HighsModelWrap &m, int numconstrs, size_t numnz, const std::vector<HighsInt> &beg,
                        const int *cind, const double *cval, const char *sense, const double *rhs) {
            if (numconstrs <= 0) return 0;
            std::vector<double> lo(numconstrs), up(numconstrs);
            for (int k = 0; k < numconstrs; ++k) rowBounds(sense[k], rhs ? rhs[k] : 0.0, lo[k], up[k]);
            std::vector<HighsInt> idx(cind ? cind : (int *) nullptr, cind ? cind + numnz : (int *) nullptr);
            auto st = m.highs.addRows(numconstrs, lo.data(), up.data(), (HighsInt) numnz,
                                      numnz ? beg.data() : nullptr, numnz ? idx.data() : nullptr,
                                      numnz ? cval : nullptr);
            if (st == HighsStatus::kError) return 1;
            for (int k = 0; k < numconstrs; ++k) m.sense.push_back(sense[k]);
            return 0;
        }

        // rows [start, start+len) row-wise; Gurobi semantics: cbeg == nullptr asks only for the count
        template<typename IdxT>
        int getRowsImpl(const HighsModelWrap &m, IdxT *numnzP, IdxT *cbeg, int *cind, double *cval, int start,
                        int len) {
            if (len <= 0) {
                *numnzP = 0;
                return 0;
            }
            HighsInt nrow = 0, nnz = 0;
            std::vector<double> lo(len), up(len);
            m.highs.getRows(start, start + len - 1, nrow, lo.data(), up.data(), nnz, nullptr, nullptr, nullptr);
            *numnzP = (IdxT) nnz;
            if (!cbeg) return 0;
            std::vector<HighsInt> st(len), ix(std::max<HighsInt>(nnz, 1));
            std::vector<double> vv(std::max<HighsInt>(nnz, 1));
            m.highs.getRows(start, start + len - 1, nrow, lo.data(), up.data(), nnz, st.data(), ix.data(), vv.data());
            for (int k = 0; k < len; ++k) cbeg[k] = (IdxT) st[k];
            for (HighsInt k = 0; k < nnz; ++k) {
                if (cind) cind[k] = ix[k];
                if (cval) cval[k] = vv[k];
            }
            return 0;
        }

        template<typename IdxT>
        int getColsImpl(const HighsModelWrap &m, IdxT *numnzP, IdxT *vbeg, int *vind, double *vval, int start,
                        int len) {
            if (len <= 0) {
                *numnzP = 0;
                return 0;
            }
            HighsInt ncol = 0, nnz = 0;
            std::vector<double> c(len), lo(len), up(len);
            m.highs.getCols(start, start + len - 1, ncol, c.data(), lo.data(), up.data(), nnz, nullptr, nullptr,
                            nullptr);
            *numnzP = (IdxT) nnz;
            if (!vbeg) return 0;
            std::vector<HighsInt> st(len), ix(std::max<HighsInt>(nnz, 1));
            std::vector<double> vv(std::max<HighsInt>(nnz, 1));
            m.highs.getCols(start, start + len - 1, ncol, c.data(), lo.data(), up.data(), nnz, st.data(), ix.data(),
                            vv.data());
            for (int k = 0; k < len; ++k) vbeg[k] = (IdxT) st[k];
            for (HighsInt k = 0; k < nnz; ++k) {
                if (vind) vind[k] = ix[k];
                if (vval) vval[k] = vv[k];
            }
            return 0;
        }
    } // namespace

    int Solver::getSlack(int first, int len, double *const values) const {
        const auto &sol = model->highs.getSolution();
        const auto &lp = model->highs.getLp();
        if ((int) sol.row_value.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) {
            int i = first + k;
            double rhs = model->sense[i] == '<' ? lp.row_upper_[i] : lp.row_lower_[i];
            values[k] = rhs - sol.row_value[i];
        }
        return 0;
    }

    int Solver::getDual(int first, int len, double *const values) const {
        const auto &sol = model->highs.getSolution();
        if ((int) sol.row_dual.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) values[k] = sol.row_dual[first + k];
        return 0;
    }

    int Solver::getCrossOver(int *const valueP) const {
        *valueP = model->opt.crossover;
        return 0;
    }

    int Solver::getNumRow(int *const valueP) const {
        *valueP = (int) model->highs.getNumRow();
        return 0;
    }

    int Solver::getNumCol(int *const valueP) const {
        *valueP = (int) model->highs.getNumCol();
        return 0;
    }

    int Solver::getStatus(int *const valueP) const {
        auto s = model->highs.getModelStatus();
        switch (s) {
            case HighsModelStatus::kOptimal:
            case HighsModelStatus::kModelEmpty:
                *valueP = SOLVER_OPTIMAL;
                break;
            case HighsModelStatus::kInfeasible:
                *valueP = SOLVER_MIP_INFEASIBLE;
                break;
            case HighsModelStatus::kUnboundedOrInfeasible:
                *valueP = SOLVER_INF_OR_UNBD;
                break;
            case HighsModelStatus::kUnbounded:
                *valueP = SOLVER_UNBOUNDED;
                break;
            case HighsModelStatus::kTimeLimit:
                *valueP = SOLVER_TIME_LIMIT;
                break;
            case HighsModelStatus::kObjectiveBound:
            case HighsModelStatus::kObjectiveTarget:
                *valueP = 6; // Gurobi CUTOFF
                break;
            case HighsModelStatus::kIterationLimit:
                *valueP = 7;
                break;
            case HighsModelStatus::kSolutionLimit:
                *valueP = 10;
                break;
            case HighsModelStatus::kInterrupt:
                *valueP = 11;
                break;
            default:
                *valueP = SOLVER_NUMERIC;
        }
        return 0;
    }

    int Solver::delConstraints(int len, int *const cind) {
        if (len <= 0) return 0;
        HighsInt nr = model->highs.getNumRow();
        std::vector<HighsInt> mask(nr, 0);
        for (int k = 0; k < len; ++k) if (cind[k] >= 0 && cind[k] < nr) mask[cind[k]] = 1;
        std::vector<HighsInt> m2 = mask;
        auto st = model->highs.deleteRows(m2.data());
        if (st == HighsStatus::kError) return 1;
        eraseByMask(model->sense, mask);
        return 0;
    }

    int Solver::reoptimize(int method) const {
        return runLp(*model, method);
    }

    int Solver::optimize() {
        int method = model->opt.method;
        return runLp(*model, method < 0 ? SOLVER_DUAL_SIMPLEX : method);
    }

    int Solver::mipOptimize() {
        auto &h = model->highs;
        applyOptions(*model);
        model->has_pend_v = model->has_pend_c = false;
        h.setOptionValue("presolve", "choose");
        h.setOptionValue("solver", "choose");
        h.setOptionValue("objective_bound", std::isfinite(model->cutoff) ? model->cutoff : kHighsInf);
        auto st = h.run();
        h.setOptionValue("objective_bound", kHighsInf);
        model->last_was_mip = true;
        return st == HighsStatus::kError ? 1 : 0;
    }

    SOLVERmodel *Solver::copyModel() const {
        auto *nm = new HighsModelWrap();
        nm->opt = model->opt;
        nm->sense = model->sense;
        nm->vtype = model->vtype;
        nm->saved_bounds = model->saved_bounds;
        nm->cutoff = model->cutoff;
        nm->sense_obj = model->sense_obj;
        applyOptions(*nm);
        nm->highs.passModel(model->highs.getModel());
        const auto &b = model->highs.getBasis();
        if (b.valid) nm->highs.setBasis(b);
        return nm;
    }

    int Solver::freeModel() {
        delete model;
        model = nullptr;
        return 0;
    }

    int Solver::loadEnv(const char *const) {
        env = new HighsEnvWrap();
        return 0;
    }

    int Solver::setEnvThreads(int value, bool if_model_free) {
        if (if_model_free) env->threads = value;
        else model->opt.threads = value;
        return 0;
    }

    int Solver::getThreads(int *const valueP) const {
        *valueP = model->opt.threads;
        return 0;
    }

    int Solver::setEnvOutputFlag(int value, bool if_model_free) {
        if (if_model_free) env->output_flag = value;
        else model->opt.output_flag = value;
        return 0;
    }

    int Solver::setEnvInfUnbdInfo(int, bool) { return 0; }

    int Solver::setEnvMIPGap(double value, bool if_model_free) {
        if (if_model_free) env->mip_gap = value;
        else model->opt.mip_gap = value;
        return 0;
    }

    int Solver::setEnvFeasibilityTol(double value, bool if_model_free) {
        if (if_model_free) env->feas_tol = value;
        else model->opt.feas_tol = value;
        return 0;
    }


    int Solver::newModel(const char *const, int numvars,
                         double *const obj, double *const lb, double *const ub, char *const vtype,
                         char **const) {
        model = new HighsModelWrap();
        if (env) model->opt = *env;
        applyOptions(*model);
        std::vector<HighsInt> beg(std::max(numvars, 1), 0);
        return addColsImpl(*model, numvars, 0, beg, nullptr, nullptr, obj, lb, ub, vtype);
    }

    int Solver::addConstraints(int numconstrs, int numnz,
                               int *const cbeg, int *const cind, double *const cval,
                               char *const sense, double *const rhs, char **const) {
        std::vector<HighsInt> beg(std::max(numconstrs, 1), 0);
        for (int k = 0; k < numconstrs && cbeg; ++k) beg[k] = cbeg[k];
        return addRowsImpl(*model, numconstrs, (size_t) numnz, beg, cind, cval, sense, rhs);
    }

    int Solver::updateModel() { return 0; }

    int Solver::write(const char *filename) const {
        return ok(model->highs.writeModel(filename));
    }

    int Solver::delVars(int len, int *const ind) {
        if (len <= 0) return 0;
        HighsInt nc = model->highs.getNumCol();
        std::vector<HighsInt> mask(nc, 0);
        for (int k = 0; k < len; ++k) if (ind[k] >= 0 && ind[k] < nc) mask[ind[k]] = 1;
        // saved bounds are keyed by column: rebuild the keys after the shift
        std::unordered_map<int, std::pair<double, double> > nb;
        int shift = 0;
        for (HighsInt j = 0; j < nc; ++j) {
            if (mask[j]) {
                ++shift;
                continue;
            }
            auto it = model->saved_bounds.find((int) j);
            if (it != model->saved_bounds.end()) nb[(int) j - shift] = it->second;
        }
        std::vector<HighsInt> m2 = mask;
        auto st = model->highs.deleteCols(m2.data());
        if (st == HighsStatus::kError) return 1;
        eraseByMask(model->vtype, mask);
        model->saved_bounds.swap(nb);
        return 0;
    }

    void Solver::freeEnv() {
        delete env;
        env = nullptr;
    }

    int Solver::getObjVal(double *const valueP) const {
        *valueP = model->highs.getInfo().objective_function_value;
        return 0;
    }

    int Solver::getObj(int first, int len, double *const values) const {
        const auto &lp = model->highs.getLp();
        for (int k = 0; k < len; ++k) values[k] = lp.col_cost_[first + k];
        return 0;
    }

    int Solver::getRhs(int first, int len, double *const values) const {
        const auto &lp = model->highs.getLp();
        for (int k = 0; k < len; ++k) {
            int i = first + k;
            values[k] = fromH(model->sense[i] == '<' ? lp.row_upper_[i] : lp.row_lower_[i]);
        }
        return 0;
    }

    int Solver::getX(int first, int len, double *const values) const {
        const auto &sol = model->highs.getSolution();
        if ((int) sol.col_value.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) values[k] = sol.col_value[first + k];
        return 0;
    }

    void Solver::getSolver(Solver *const solver) {
        model = solver->copyModel();
        env = solver->passEnv();
    }

    void Solver::getEnv(Solver *const solver) {
        env = solver->passEnv();
    }

    SOLVERenv *Solver::passEnv() const {
        return env;
    }

    int Solver::getRC(int first, int len, double *const values) const {
        const auto &sol = model->highs.getSolution();
        if ((int) sol.col_dual.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) values[k] = sol.col_dual[first + k];
        return 0;
    }

    int Solver::changeObj(int first, int len, double *const values) {
        if (len <= 0) return 0;
        return ok(model->highs.changeColsCost(first, first + len - 1, values));
    }

    int Solver::setRhs(int first, int len, char *sense, double *const values) {
        for (int k = 0; k < len; ++k) {
            int i = first + k;
            double lo, up;
            rowBounds(sense[k], values[k], lo, up);
            model->sense[i] = sense[k];
            if (ok(model->highs.changeRowBounds(i, lo, up))) return 1;
        }
        return 0;
    }

    int Solver::setRhs(int first, int len, double *const values) {
        for (int k = 0; k < len; ++k) {
            int i = first + k;
            double lo, up;
            rowBounds(model->sense[i], values[k], lo, up);
            if (ok(model->highs.changeRowBounds(i, lo, up))) return 1;
        }
        return 0;
    }

    int Solver::changeCoeffs(int cnt, int *const cind, int *const vind, double *const val) {
        for (int k = 0; k < cnt; ++k) if (ok(model->highs.changeCoeff(cind[k], vind[k], val[k]))) return 1;
        return 0;
    }

    int Solver::XchangeCoeffs(size_t cnt, int *const cind, int *const vind, double *const val) {
        for (size_t k = 0; k < cnt; ++k) if (ok(model->highs.changeCoeff(cind[k], vind[k], val[k]))) return 1;
        return 0;
    }

    int Solver::addConstraint(int numnz, int *const cind, double *const cval, char sense, double rhs,
                              const char *const) {
        std::vector<HighsInt> beg(1, 0);
        char s[1] = {sense};
        double r[1] = {rhs};
        return addRowsImpl(*model, 1, (size_t) numnz, beg, cind, cval, s, r);
    }

    int Solver::addVars(int numvars, int numnz, int *const vbeg, int *const vind, double *const vval,
                        double *const obj, double *const lb, double *const ub, char *const vtype, char **const) {
        std::vector<HighsInt> beg(std::max(numvars, 1), 0);
        for (int k = 0; k < numvars && vbeg; ++k) beg[k] = vbeg[k];
        return addColsImpl(*model, numvars, (size_t) numnz, beg, vind, vval, obj, lb, ub, vtype);
    }

    int Solver::addVar(int numnz, int *const vind, double *const vval, double obj, double lb, double ub,
                       char vtype, const char *const) {
        std::vector<HighsInt> beg(1, 0);
        double o[1] = {obj}, l[1] = {lb}, u[1] = {ub};
        char t[1] = {vtype};
        return addColsImpl(*model, 1, (size_t) numnz, beg, vind, vval, o, l, u, t);
    }

    int Solver::XaddVars(int numvars, size_t numnz, size_t *const vbeg, int *const vind, double *const vval,
                         double *const obj, double *const lb, double *const ub, char *const vtype, char **const) {
        std::vector<HighsInt> beg(std::max(numvars, 1), 0);
        for (int k = 0; k < numvars && vbeg; ++k) beg[k] = (HighsInt) vbeg[k];
        return addColsImpl(*model, numvars, numnz, beg, vind, vval, obj, lb, ub, vtype);
    }

    int Solver::XaddConstraints(int numconstrs, size_t numnz, size_t *const cbeg, int *const cind,
                                double *const cval, char *const sense, double *const rhs, char **const) {
        std::vector<HighsInt> beg(std::max(numconstrs, 1), 0);
        for (int k = 0; k < numconstrs && cbeg; ++k) beg[k] = (HighsInt) cbeg[k];
        return addRowsImpl(*model, numconstrs, numnz, beg, cind, cval, sense, rhs);
    }

    int Solver::getConstraints(int *const numnzP, int *const cbeg, int *const cind, double *const cval,
                               int start, int len) const {
        return getRowsImpl<int>(*model, numnzP, cbeg, cind, cval, start, len);
    }

    int Solver::getVars(int *const numnzP, int *const vbeg, int *const vind, double *const vval, int start,
                        int len) const {
        return getColsImpl<int>(*model, numnzP, vbeg, vind, vval, start, len);
    }

    int Solver::XgetConstraints(size_t *const numnzP, size_t *const cbeg, int *const cind, double *const cval,
                                int start, int len) const {
        return getRowsImpl<size_t>(*model, numnzP, cbeg, cind, cval, start, len);
    }

    int Solver::XgetVars(size_t *const numnzP, size_t *const vbeg, int *const vind, double *const vval,
                         int start, int len) const {
        return getColsImpl<size_t>(*model, numnzP, vbeg, vind, vval, start, len);
    }

    int Solver::setEnvCrossOver(int value) const {
        model->opt.crossover = value;
        return 0;
    }

    int Solver::setEnvCutoff(double value) {
        model->cutoff = value >= 1e30 ? std::numeric_limits<double>::infinity() : value;
        return 0;
    }

    int Solver::setVTypeArray(int first, int len, char *const newvalues) {
        setTypes(*model, first, len, newvalues);
        return 0;
    }

    int Solver::setEnvMethod(int value) const {
        model->opt.method = value;
        return 0;
    }

    int Solver::getEnvMethod(int *value) const {
        *value = model->opt.method;
        return 0;
    }

    int Solver::setEnvTimeLimit(double value) {
        model->opt.time_limit = value >= 1e30 ? std::numeric_limits<double>::infinity() : value;
        return 0;
    }

    int Solver::setModelSense(int value) {
        model->sense_obj = value;
        return ok(model->highs.changeObjectiveSense(value == SOLVER_MAX_SENSE ? ObjSense::kMaximize
                                                                               : ObjSense::kMinimize));
    }

    int Solver::setVBasis(int first, int len, int *vbasis) {
        HighsInt nc = model->highs.getNumCol();
        if (!model->has_pend_v) {
            model->pend_vbasis.assign(nc, -1);
            const auto &b = model->highs.getBasis();
            if (b.valid && (HighsInt) b.col_status.size() == nc)
                for (HighsInt j = 0; j < nc; ++j) {
                    auto s = b.col_status[j];
                    model->pend_vbasis[j] = s == HighsBasisStatus::kBasic ? 0
                                            : s == HighsBasisStatus::kUpper ? -2
                                            : s == HighsBasisStatus::kZero ? -3 : -1;
                }
        }
        for (int k = 0; k < len && first + k < nc; ++k) model->pend_vbasis[first + k] = vbasis[k];
        model->has_pend_v = true;
        return 0;
    }

    int Solver::setCBasis(int first, int len, int *cbasis) {
        HighsInt nr = model->highs.getNumRow();
        if (!model->has_pend_c) {
            model->pend_cbasis.assign(nr, 0);
            const auto &b = model->highs.getBasis();
            if (b.valid && (HighsInt) b.row_status.size() == nr)
                for (HighsInt i = 0; i < nr; ++i)
                    model->pend_cbasis[i] = b.row_status[i] == HighsBasisStatus::kBasic ? 0 : -1;
        }
        for (int k = 0; k < len && first + k < nr; ++k) model->pend_cbasis[first + k] = cbasis[k];
        model->has_pend_c = true;
        return 0;
    }

    int Solver::getVBasis(int first, int len, int *vbasis) const {
        const auto &b = model->highs.getBasis();
        if (!b.valid || (int) b.col_status.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) {
            auto s = b.col_status[first + k];
            vbasis[k] = s == HighsBasisStatus::kBasic ? 0
                        : s == HighsBasisStatus::kUpper ? -2
                        : s == HighsBasisStatus::kZero ? -3 : -1;
        }
        return 0;
    }

    int Solver::getCBasis(int first, int len, int *cbasis) const {
        const auto &b = model->highs.getBasis();
        if (!b.valid || (int) b.row_status.size() < first + len) return 1;
        for (int k = 0; k < len; ++k) cbasis[k] = b.row_status[first + k] == HighsBasisStatus::kBasic ? 0 : -1;
        return 0;
    }

    int Solver::getSense(int first, int len, char *sense) {
        for (int k = 0; k < len; ++k) sense[k] = model->sense[first + k];
        return 0;
    }

    int Solver::setColLower(int col, double value) {
        const auto &lp = model->highs.getLp();
        return ok(model->highs.changeColBounds(col, toH(value), lp.col_upper_[col]));
    }

    int Solver::setColUpper(int col, double value) {
        const auto &lp = model->highs.getLp();
        return ok(model->highs.changeColBounds(col, lp.col_lower_[col], toH(value)));
    }

    int Solver::getColLower(int col, double *value) const {
        *value = fromH(model->highs.getLp().col_lower_[col]);
        return 0;
    }

    int Solver::getColUpper(int col, double *value) const {
        *value = fromH(model->highs.getLp().col_upper_[col]);
        return 0;
    }

    int Solver::removeColLower(int col) {
        const auto &lp = model->highs.getLp();
        return ok(model->highs.changeColBounds(col, -kHighsInf, lp.col_upper_[col]));
    }

    int Solver::removeColUpper(int col) {
        const auto &lp = model->highs.getLp();
        return ok(model->highs.changeColBounds(col, lp.col_lower_[col], kHighsInf));
    }

    int Solver::getCoeff(int row, int col, double &value) const {
        return ok(model->highs.getCoeff(row, col, value));
    }

    int Solver::getSolCount(int *valueP) const {
        const auto &sol = model->highs.getSolution();
        *valueP = (model->last_was_mip && sol.value_valid) ? 1 : 0;
        return 0;
    }

    int Solver::getObjFromPool(int, double *valueP) const {
        *valueP = model->highs.getInfo().objective_function_value;
        return 0;
    }

    int Solver::getSolFromPool(int, int first, int len, double *values) const {
        return getX(first, len, values);
    }

    int Solver::readModel(const char *filename) {
        model = new HighsModelWrap();
        if (env) model->opt = *env;
        applyOptions(*model);
        if (ok(model->highs.readModel(filename))) return 1;
        const auto &lp = model->highs.getLp();
        model->sense.resize(lp.num_row_);
        for (HighsInt i = 0; i < lp.num_row_; ++i)
            model->sense[i] = lp.row_lower_[i] == lp.row_upper_[i] ? '='
                              : lp.row_lower_[i] <= -kHighsInf ? '<' : '>';
        model->vtype.assign(lp.num_col_, 'C');
        for (HighsInt j = 0; j < (HighsInt) lp.integrality_.size(); ++j)
            if (lp.integrality_[j] == HighsVarType::kInteger) model->vtype[j] = 'I';
        return 0;
    }
#endif
}
