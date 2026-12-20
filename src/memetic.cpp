// Thuat toan Memetic cho TOPTW.
//  - Quan the nho cac nghiem kha thi, khong trung tap khach.
//  - Lai ghep: theo tuyen (m >= 2) hoac cat theo thoi gian (ghep dau tuyen cua A voi duoi tuyen cua B).
//  - Giao duc (education): LNS pha/dung lai voi tieu chi chap nhan mo phong luyen kim, kem
//    tim kiem cuc bo: Replace, Or-opt/2-opt trong tuyen, Relocate giua cac tuyen.
//  - Kho tuyen + ghep tuyen: chon m tuyen roi nhau co tong loi ich lon nhat bang nhanh can.
// Moi toan tu chi sinh nghiem kha thi; nghiem tot nhat duoc checker noi bo xac nhan truoc khi ghi.
#include <chrono>
#include <unordered_set>
#include "toptw.hpp"

typedef unsigned long long u64;

struct Rng {
    u64 s;
    explicit Rng(u64 seed) : s(seed * 0x9E3779B97F4A7C15ULL + 0x1234567ULL) { for (int i = 0; i < 8; i++) next(); }
    u64 next() { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 0x2545F4914F6CDD1DULL; }
    int below(int n) { return (int)(next() % (u64)n); }
    double u01() { return (double)(next() >> 11) * (1.0 / 9007199254740992.0); }
};

struct Route {
    std::vector<int> seq;
    std::vector<T> start, wait, maxShift;
    T endArr = 0;
    u64 ver = 0;                 // dinh danh noi dung tuyen, doi moi lan tuyen thay doi
};

struct Sol {
    std::vector<Route> R;
    std::vector<char> vis;
    long long profit = 0;
};

struct PoolRoute {
    std::vector<int> seq;
    int profit;
    std::vector<u64> mask;
};

struct Memetic {
    const Instance& I;
    int m;
    Rng rng;
    std::vector<int> cand;                 // khach hang co the phuc vu
    std::vector<double> pw[4];             // profit^alpha
    std::vector<u64> zob;
    double avgProfit = 1;
    std::vector<int> buf;                  // bo dem cho cac phep thu
    // Bo nho dem vi tri chen tot nhat theo (khach, o tuyen), hop le khi phien ban tuyen con khop.
    mutable u64 verCounter = 0;
    std::vector<u64> cVer;
    std::vector<int> cPos;
    std::vector<T> cShift;

    // tham so
    int popSize = 8, eduIters = 400, packEvery = 10, restartGens = 60;
    double ruinFrac = 0.1, tempFactor = 0.3, segFrac = 0.25;
    bool useTwoOptStar = true, richPool = true, keepBest = true;
    double tieProb = 1.0;        // xac suat nhan nghiem cung loi ich nhung tong thoi gian dai hon
    double timeLimit = 55;

    // trang thai toan cuc
    std::chrono::steady_clock::time_point t0;
    std::vector<std::vector<int>> best;
    long long bestProfit = -1;
    double bestTime = 0;
    std::string outPath;
    std::ofstream log;
    long long lnsIters = 0;

    std::vector<PoolRoute> pool;
    std::unordered_set<u64> poolKeys;

    Memetic(const Instance& inst, int m_, u64 seed) : I(inst), m(m_), rng(seed), zob(inst.n + 1), best(m_) {
        cVer.assign((size_t)(inst.n + 1) * m_, 0); cPos.assign(cVer.size(), -1); cShift.assign(cVer.size(), 0);
        for (int a = 1; a <= 3; a++) pw[a].assign(I.n + 1, 0);
        double sum = 0;
        for (int k = 1; k <= I.n; k++) {
            zob[k] = rng.next();
            T st = std::max(I.open[k], I.open[0] + I.d(0, k));
            if (I.profit[k] > 0 && st <= I.close[k] && st + I.serv[k] + I.d(k, 0) <= I.tmax) {
                cand.push_back(k);
                sum += I.profit[k];
                for (int a = 1; a <= 3; a++) pw[a][k] = std::pow((double)I.profit[k], a);
            }
        }
        if (!cand.empty()) avgProfit = sum / cand.size();
    }

    double elapsed() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
    bool timeUp() const { return elapsed() >= timeLimit; }

    // ---------- lich trinh tuyen ----------
    // Tra ve -1 neu tuyen kha thi; nguoc lai tra ve vi tri vi pham dau tien (sz = ve depot tre).
    int recompute(Route& r) const {
        int sz = (int)r.seq.size(), viol = -1;
        r.ver = ++verCounter;
        r.start.resize(sz); r.wait.resize(sz); r.maxShift.resize(sz);
        T t = I.open[0];
        int prev = 0;
        for (int p = 0; p < sz; p++) {
            int c = r.seq[p];
            T arr = t + I.d(prev, c);
            r.start[p] = std::max(I.open[c], arr);
            r.wait[p] = r.start[p] - arr;
            if (r.start[p] > I.close[c] && viol < 0) viol = p;
            t = r.start[p] + I.serv[c];
            prev = c;
        }
        r.endArr = t + I.d(prev, 0);
        if (r.endArr > I.tmax && viol < 0) viol = sz;
        T slack = I.tmax - r.endArr;
        for (int p = sz; p-- > 0;) {
            r.maxShift[p] = std::min(I.close[r.seq[p]] - r.start[p], slack);
            slack = r.wait[p] + r.maxShift[p];
        }
        return viol;
    }

    // Sau khi go khach, khoang cach bi cat co the vi pham bat dang thuc tam giac: sua bang cach bo khach vi pham.
    void fix(Sol& s, int ri) const {
        Route& r = s.R[ri];
        for (;;) {
            int v = recompute(r);
            if (v < 0) return;
            int idx = std::min(v, (int)r.seq.size() - 1);
            int c = r.seq[idx];
            s.vis[c] = 0; s.profit -= I.profit[c];
            r.seq.erase(r.seq.begin() + idx);
        }
    }

    // Thoi diem ve depot cua mot day khach, -1 neu khong kha thi.
    T simEnd(const std::vector<int>& q) const {
        T t = I.open[0];
        int prev = 0;
        for (int c : q) {
            t = std::max(I.open[c], t + I.d(prev, c));
            if (t > I.close[c]) return -1;
            t += I.serv[c];
            prev = c;
        }
        t += I.d(prev, 0);
        return t <= I.tmax ? t : -1;
    }

    // Vi tri chen k vao tuyen r co do dich nho nhat (O(1) moi vi tri nho MaxShift); -1 neu khong chen duoc.
    int evalInsert(const Route& r, int k, T& bestShift) const {
        int sz = (int)r.seq.size(), bp = -1;
        for (int p = 0; p <= sz; p++) {
            int prev = p ? r.seq[p - 1] : 0;
            int next = p < sz ? r.seq[p] : 0;
            T dep = p ? r.start[p - 1] + I.serv[prev] : I.open[0];
            if (dep > I.close[k]) break;                 // dep tang dan theo vi tri: cac vi tri sau cung khong duoc
            if (p < sz && r.start[p] + r.maxShift[p] < I.open[k] + I.serv[k]) continue;   // khach sau phai bat dau truoc khi k xong
            T st = std::max(I.open[k], dep + I.d(prev, k));
            if (st > I.close[k]) continue;
            T shift = st + I.serv[k] + I.d(k, next) - (dep + I.d(prev, next));
            T slack = p < sz ? r.wait[p] + r.maxShift[p] : I.tmax - r.endArr;
            if (shift > slack) continue;
            if (bp < 0 || shift < bestShift) { bestShift = shift; bp = p; }
        }
        return bp;
    }

    // evalInsert co bo nho dem: ri la chi so o tuyen trong nghiem.
    int evalCached(const Route& r, int ri, int k, T& shift) {
        size_t idx = (size_t)k * m + ri;
        if (cVer[idx] != r.ver) { cPos[idx] = evalInsert(r, k, cShift[idx]); cVer[idx] = r.ver; }
        shift = cShift[idx];
        return cPos[idx];
    }

    Sol emptySol() const {
        Sol s;
        s.R.resize(m);
        s.vis.assign(I.n + 1, 0);
        for (auto& r : s.R) recompute(r);
        return s;
    }

    // ---------- chen tham lam (co nhieu) ----------
    void insertAll(Sol& s, double noise, int alpha) {
        std::vector<int> U;
        for (int k : cand) if (!s.vis[k]) U.push_back(k);
        size_t n = U.size();
        std::vector<T> sh(n * m);
        std::vector<int> ps(n * m);
        for (size_t u = 0; u < n; u++)
            for (int r = 0; r < m; r++) ps[u * m + r] = evalCached(s.R[r], r, U[u], sh[u * m + r]);
        const T minShift = SCALE / 100;
        for (;;) {
            double bestRatio = -1;
            int bu = -1, br = -1;
            for (size_t u = 0; u < n; u++) {
                if (U[u] < 0) continue;
                for (int r = 0; r < m; r++) {
                    if (ps[u * m + r] < 0) continue;
                    double ratio = pw[alpha][U[u]] / (double)std::max(sh[u * m + r], minShift);
                    if (noise > 0) ratio *= 1.0 + noise * rng.u01();
                    if (ratio > bestRatio) { bestRatio = ratio; bu = (int)u; br = r; }
                }
            }
            if (bu < 0) return;
            int k = U[bu];
            Route& r = s.R[br];
            r.seq.insert(r.seq.begin() + ps[bu * m + br], k);
            recompute(r);
            s.vis[k] = 1; s.profit += I.profit[k];
            U[bu] = -1;
            // Chen them khach chi lam tuyen chat hon: vi tri da khong kha thi thi khong can tinh lai.
            for (size_t u = 0; u < n; u++)
                if (U[u] >= 0 && ps[u * m + br] >= 0) ps[u * m + br] = evalCached(r, br, U[u], sh[u * m + br]);
        }
    }

    // ---------- Replace: doi khach chua phuc vu lay khach loi ich thap hon tai cung vi tri ----------
    bool replaceMove(Sol& s) {
        bool any = false, improved = true;
        while (improved) {
            improved = false;
            for (int k : cand) {
                if (s.vis[k]) continue;
                int bestGain = 0, br = -1, bp = -1;
                for (int ri = 0; ri < m; ri++) {
                    const Route& r = s.R[ri];
                    int sz = (int)r.seq.size();
                    for (int p = 0; p < sz; p++) {
                        int gain = I.profit[k] - I.profit[r.seq[p]];
                        if (gain <= bestGain) continue;
                        int prev = p ? r.seq[p - 1] : 0;
                        T dep = p ? r.start[p - 1] + I.serv[prev] : I.open[0];
                        T st = std::max(I.open[k], dep + I.d(prev, k));
                        if (st > I.close[k]) continue;
                        if (p + 1 < sz) {
                            T newArr = st + I.serv[k] + I.d(k, r.seq[p + 1]);
                            T oldArr = r.start[p + 1] - r.wait[p + 1];
                            if (newArr - oldArr > r.wait[p + 1] + r.maxShift[p + 1]) continue;
                        } else if (st + I.serv[k] + I.d(k, 0) > I.tmax) continue;
                        bestGain = gain; br = ri; bp = p;
                    }
                }
                if (br < 0) continue;
                Route& r = s.R[br];
                s.vis[r.seq[bp]] = 0; s.vis[k] = 1;
                r.seq[bp] = k;
                s.profit += bestGain;
                recompute(r);
                improved = any = true;
            }
        }
        return any;
    }

    // ---------- Or-opt va 2-opt trong tuyen (cua so vi tri), giam thoi diem ve depot ----------
    void durationLS(Sol& s, int ri) {
        const int W = 6;
        Route& r = s.R[ri];
        for (int guard = 0; guard < 60; guard++) {
            int sz = (int)r.seq.size();
            bool imp = false;
            for (int i = 0; i < sz && !imp; i++)
                for (int j = std::max(0, i - W); j <= std::min(sz - 1, i + W) && !imp; j++) {
                    if (j == i) continue;
                    buf = r.seq;
                    int c = buf[i];
                    buf.erase(buf.begin() + i);
                    buf.insert(buf.begin() + j, c);
                    T e = simEnd(buf);
                    if (e >= 0 && e < r.endArr) { r.seq.swap(buf); recompute(r); imp = true; }
                }
            for (int i = 0; i < sz && !imp; i++)
                for (int j = i + 1; j <= std::min(sz - 1, i + W) && !imp; j++) {
                    buf = r.seq;
                    std::reverse(buf.begin() + i, buf.begin() + j + 1);
                    T e = simEnd(buf);
                    if (e >= 0 && e < r.endArr) { r.seq.swap(buf); recompute(r); imp = true; }
                }
            if (!imp) return;
        }
    }

    // ---------- Relocate giua cac tuyen, giam tong thoi diem ve depot ----------
    void relocateInter(Sol& s) {
        std::vector<int> tmpB;
        for (int guard = 0; guard < 40; guard++) {
            bool imp = false;
            for (int a = 0; a < m && !imp; a++) {
                Route& A = s.R[a];
                for (int i = 0; i < (int)A.seq.size() && !imp; i++) {
                    int c = A.seq[i];
                    buf = A.seq;
                    buf.erase(buf.begin() + i);
                    T ea = simEnd(buf);
                    if (ea < 0) continue;
                    T gainA = A.endArr - ea;
                    if (gainA <= 0) continue;
                    for (int b = 0; b < m; b++) {
                        if (b == a) continue;
                        Route& B = s.R[b];
                        T shift;
                        int pos = evalInsert(B, c, shift);
                        if (pos < 0) continue;
                        tmpB = B.seq;
                        tmpB.insert(tmpB.begin() + pos, c);
                        T eb = simEnd(tmpB);
                        if (eb < 0 || eb - B.endArr >= gainA) continue;
                        A.seq.swap(buf); B.seq.swap(tmpB);
                        recompute(A); recompute(B);
                        imp = true;
                        break;
                    }
                }
            }
            if (!imp) return;
        }
    }

    // ---------- 2-opt*: trao doi duoi giua hai tuyen, giam tong thoi diem ve depot ----------
    // Noi dau tuyen A (den het vi tri i-1) voi duoi tuyen B (tu vi tri j); kiem tra kha thi O(1) bang MaxShift.
    bool joinOk(const Route& A, int i, const Route& B, int j) const {
        int prev = i ? A.seq[i - 1] : 0;
        T dep = i ? A.start[i - 1] + I.serv[prev] : I.open[0];
        if (j == (int)B.seq.size()) return dep + I.d(prev, 0) <= I.tmax;
        T arr = dep + I.d(prev, B.seq[j]);
        return arr - (B.start[j] - B.wait[j]) <= B.wait[j] + B.maxShift[j];
    }

    void twoOptStar(Sol& s) {
        std::vector<int> na, nb;
        for (int guard = 0; guard < 20; guard++) {
            bool imp = false;
            for (int a = 0; a < m && !imp; a++)
                for (int b = a + 1; b < m && !imp; b++) {
                    Route& A = s.R[a];
                    Route& B = s.R[b];
                    int sa = (int)A.seq.size(), sb = (int)B.seq.size();
                    for (int i = 0; i <= sa && !imp; i++)
                        for (int j = 0; j <= sb && !imp; j++) {
                            if ((i == 0 && j == 0) || (i == sa && j == sb)) continue;
                            if (!joinOk(A, i, B, j) || !joinOk(B, j, A, i)) continue;
                            na.assign(A.seq.begin(), A.seq.begin() + i);
                            na.insert(na.end(), B.seq.begin() + j, B.seq.end());
                            nb.assign(B.seq.begin(), B.seq.begin() + j);
                            nb.insert(nb.end(), A.seq.begin() + i, A.seq.end());
                            T ea = simEnd(na), eb = simEnd(nb);
                            if (ea < 0 || eb < 0 || ea + eb >= A.endArr + B.endArr) continue;
                            A.seq.swap(na); B.seq.swap(nb);
                            recompute(A); recompute(B);
                            imp = true;
                        }
                }
            if (!imp) return;
        }
    }

    void improve(Sol& s) {
        for (int round = 0; round < 3; round++) {
            long long before = s.profit;
            for (int r = 0; r < m; r++) durationLS(s, r);
            if (m > 1) { relocateInter(s); if (useTwoOptStar) twoOptStar(s); }
            insertAll(s, 0, 2);
            if (replaceMove(s)) insertAll(s, 0, 2);
            if (s.profit == before) break;
        }
    }

    // ---------- pha (ruin) ----------
    void ruin(Sol& s) {
        std::vector<int> visited;
        for (auto& r : s.R) for (int c : r.seq) visited.push_back(c);
        int total = (int)visited.size();
        if (!total) return;
        std::vector<char> rem(I.n + 1, 0);
        int op = rng.below(10);
        if (op < 4) {                       // go mot doan lien tiep trong tuyen
            int forced;
            do forced = rng.below(m); while (s.R[forced].seq.empty());
            for (int ri = 0; ri < m; ri++) {
                auto& q = s.R[ri].seq;
                int sz = (int)q.size();
                if (!sz || (ri != forced && rng.u01() > 0.7)) continue;
                int cnt = rng.below(20) == 0 ? sz : 1 + rng.below(std::max(1, (int)(sz * segFrac + 0.5)));
                int from = rng.below(sz - cnt + 1);
                for (int p = from; p < from + cnt; p++) rem[q[p]] = 1;
            }
        } else {
            int q = 1 + rng.below(std::max(1, (int)(total * ruinFrac)));
            if (op < 7) {                   // go ngau nhien
                for (int i = 0; i < q; i++) std::swap(visited[i], visited[i + rng.below(total - i)]);
            } else {                        // go cac khach gan mot khach hat giong
                int seed = cand[rng.below((int)cand.size())];
                std::sort(visited.begin(), visited.end(), [&](int x, int y) { return I.d(seed, x) < I.d(seed, y); });
            }
            for (int i = 0; i < q; i++) rem[visited[i]] = 1;
        }
        for (int ri = 0; ri < m; ri++) {
            auto& q = s.R[ri].seq;
            size_t w = 0;
            for (int c : q) {
                if (rem[c]) { s.vis[c] = 0; s.profit -= I.profit[c]; }
                else q[w++] = c;
            }
            q.resize(w);
            fix(s, ri);
        }
    }

    // ---------- ghi nhan nghiem tot nhat ----------
    void record(const Sol& s) {
        std::vector<std::vector<int>> r;
        for (auto& x : s.R) r.push_back(x.seq);
        long long p;
        std::string err;
        if (!verify(I, r, m, p, err) || p != s.profit) {
            fprintf(stderr, "LOI NOI BO: nghiem khong hop le (%s), bo qua\n", err.c_str());
            return;
        }
        best = r; bestProfit = p; bestTime = elapsed();
        if (log.is_open()) log << bestTime << ',' << p << std::endl;
        if (!outPath.empty()) {
            std::string tmp = outPath + ".tmp";
            { std::ofstream o(tmp); o << formatSolution(best); }
            if (rename(tmp.c_str(), outPath.c_str()) != 0) fprintf(stderr, "Canh bao: khong ghi duoc %s\n", outPath.c_str());
        }
    }

    // ---------- giao duc: LNS + SA ----------
    Sol educate(Sol cur, int iters) {
        Sol bestLocal = cur;
        if (cur.profit > bestProfit) record(cur);
        double temp0 = tempFactor * avgProfit;
        for (int it = 0; it < iters; it++) {
            if (timeUp()) break;
            lnsIters++;
            Sol nxt = cur;
            ruin(nxt);
            insertAll(nxt, rng.below(4) ? 0.2 : 1.0, 1 + rng.below(3));
            if (replaceMove(nxt)) insertAll(nxt, 0, 2);
            if (nxt.profit >= cur.profit) improve(nxt);
            long long delta = nxt.profit - cur.profit;
            double temp = temp0 * (1.0 - (double)it / iters);
            bool accept = delta > 0 || (delta < 0 && temp > 1e-9 && rng.u01() < std::exp((double)delta / temp));
            if (delta == 0) {
                accept = true;
                if (tieProb < 1.0) {
                    T dn = 0, dc = 0;
                    for (int r = 0; r < m; r++) { dn += nxt.R[r].endArr; dc += cur.R[r].endArr; }
                    accept = dn <= dc || rng.u01() < tieProb;
                }
            }
            if (accept) {
                cur.R.swap(nxt.R); cur.vis.swap(nxt.vis); cur.profit = nxt.profit;
                if (cur.profit > bestLocal.profit) {
                    bestLocal = cur;
                    if (richPool) addToPool(cur);
                    if (cur.profit > bestProfit) record(cur);
                }
            }
        }
        return bestLocal;
    }

    Sol construct() {
        Sol s = emptySol();
        insertAll(s, 0.5, 1 + rng.below(3));
        improve(s);
        return s;
    }

    // ---------- lai ghep ----------
    Sol crossover(const Sol& A, const Sol& B) {
        Sol c = emptySol();
        auto take = [&](int ri, int k) { c.R[ri].seq.push_back(k); c.vis[k] = 1; c.profit += I.profit[k]; };
        if (m >= 2 && rng.below(2)) {
            // Theo tuyen: giu mot so tuyen cua A, lap cac tuyen con lai bang tuyen cua B (bo khach trung).
            std::vector<int> ord(m);
            for (int i = 0; i < m; i++) ord[i] = i;
            for (int i = 0; i < m; i++) std::swap(ord[i], ord[i + rng.below(m - i)]);
            int keep = 1 + rng.below(m - 1), ri = 0;
            for (; ri < keep; ri++) for (int k : A.R[ord[ri]].seq) take(ri, k);
            std::vector<int> bo(m);
            for (int i = 0; i < m; i++) bo[i] = i;
            auto left = [&](int b) { long long p = 0; for (int k : B.R[b].seq) if (!c.vis[k]) p += I.profit[k]; return p; };
            std::vector<long long> lp(m);
            for (int i = 0; i < m; i++) lp[i] = left(i);
            std::sort(bo.begin(), bo.end(), [&](int x, int y) { return lp[x] > lp[y]; });
            for (int bi = 0; ri < m; ri++, bi++)
                for (int k : B.R[bo[bi]].seq) if (!c.vis[k]) take(ri, k);
            for (int r = 0; r < m; r++) fix(c, r);
        } else {
            // Cat theo thoi gian: dau tuyen cua A (bat dau phuc vu <= tau) noi voi duoi tuyen cua B.
            T tau = I.open[0] + (T)((0.15 + 0.7 * rng.u01()) * (double)(I.tmax - I.open[0]));
            int off = rng.below(m);
            for (int r = 0; r < m; r++) {
                const Route& a = A.R[r];
                for (size_t p = 0; p < a.seq.size() && a.start[p] <= tau; p++) take(r, a.seq[p]);
            }
            for (int r = 0; r < m; r++) {
                fix(c, r);
                const Route& b = B.R[(r + off) % m];
                Route& cr = c.R[r];
                T t = cr.seq.empty() ? I.open[0] : cr.start.back() + I.serv[cr.seq.back()];
                int prev = cr.seq.empty() ? 0 : cr.seq.back();
                for (size_t p = 0; p < b.seq.size(); p++) {
                    int k = b.seq[p];
                    if (b.start[p] <= tau || c.vis[k]) continue;
                    T st = std::max(I.open[k], t + I.d(prev, k));
                    if (st > I.close[k] || st + I.serv[k] + I.d(k, 0) > I.tmax) continue;
                    take(r, k);
                    t = st + I.serv[k]; prev = k;
                }
                fix(c, r);
            }
        }
        insertAll(c, 0.2, 2);
        return c;
    }

    // ---------- kho tuyen + ghep tuyen ----------
    void addToPool(const Sol& s) {
        if (m < 2) return;
        size_t W = (I.n + 64) / 64;
        for (auto& r : s.R) {
            if (r.seq.empty()) continue;
            u64 key = 0;
            int p = 0;
            for (int c : r.seq) { key ^= zob[c]; p += I.profit[c]; }
            if (!poolKeys.insert(key).second) continue;
            PoolRoute pr{r.seq, p, std::vector<u64>(W, 0)};
            for (int c : r.seq) pr.mask[c >> 6] |= 1ULL << (c & 63);
            pool.push_back(std::move(pr));
        }
        if (pool.size() > 6000) {
            std::sort(pool.begin(), pool.end(), [](const PoolRoute& a, const PoolRoute& b) { return a.profit > b.profit; });
            pool.resize(3000);
            poolKeys.clear();
            for (auto& pr : pool) { u64 key = 0; for (int c : pr.seq) key ^= zob[c]; poolKeys.insert(key); }
        }
    }

    long long packBest, packNodes;
    std::vector<int> packCur, packSel;
    std::vector<u64> packUsed;

    void packDfs(int from, int depth, long long sum) {
        if (sum > packBest) { packBest = sum; packSel = packCur; }
        if (depth == m) return;
        size_t W = packUsed.size();
        for (int i = from; i < (int)pool.size(); i++) {
            if (sum + (long long)(m - depth) * pool[i].profit <= packBest) return;
            if (++packNodes > 400000) return;
            bool disjoint = true;
            for (size_t w = 0; w < W; w++) if (packUsed[w] & pool[i].mask[w]) { disjoint = false; break; }
            if (!disjoint) continue;
            for (size_t w = 0; w < W; w++) packUsed[w] |= pool[i].mask[w];
            packCur.push_back(i);
            packDfs(i + 1, depth + 1, sum + pool[i].profit);
            packCur.pop_back();
            for (size_t w = 0; w < W; w++) packUsed[w] &= ~pool[i].mask[w];
        }
    }

    Sol pack() {
        std::sort(pool.begin(), pool.end(), [](const PoolRoute& a, const PoolRoute& b) { return a.profit > b.profit; });
        packBest = -1; packNodes = 0;
        packCur.clear(); packSel.clear();
        packUsed.assign((I.n + 64) / 64, 0);
        packDfs(0, 0, 0);
        Sol s = emptySol();
        int ri = 0;
        for (int idx : packSel) {
            s.R[ri].seq = pool[idx].seq;
            for (int c : pool[idx].seq) { s.vis[c] = 1; s.profit += I.profit[c]; }
            fix(s, ri++);
        }
        return s;
    }

    // ---------- quan the ----------
    struct Member { Sol s; u64 sig; };
    std::vector<Member> pop;

    u64 signature(const Sol& s) const {
        u64 h = 0;
        for (int k = 1; k <= I.n; k++) if (s.vis[k]) h ^= zob[k];
        return h;
    }

    void addToPop(const Sol& s) {
        u64 sig = signature(s);
        for (auto& p : pop) if (p.sig == sig) return;
        if ((int)pop.size() < popSize) { pop.push_back({s, sig}); return; }
        int worst = 0;
        for (int i = 1; i < (int)pop.size(); i++) if (pop[i].s.profit < pop[worst].s.profit) worst = i;
        if (s.profit >= pop[worst].s.profit) pop[worst] = {s, sig};
    }

    void run() {
        long long gen = 0, lastBestGen = 0, lastBest = -1;
        while ((int)pop.size() < popSize && !timeUp()) {
            Sol s = educate(construct(), eduIters / 2);
            addToPool(s);
            size_t before = pop.size();
            addToPop(s);
            if (pop.size() == before && ++gen > 4 * popSize) break;   // khong tao them duoc nghiem khac nhau
        }
        gen = 0;
        while (!timeUp() && !pop.empty()) {
            gen++;
            int a = rng.below((int)pop.size()), a2 = rng.below((int)pop.size());
            if (pop[a2].s.profit > pop[a].s.profit) a = a2;
            int b = rng.below((int)pop.size());
            Sol child = pop.size() > 1 && b != a ? crossover(pop[a].s, pop[b].s) : pop[a].s;
            improve(child);
            child = educate(child, eduIters);
            addToPool(child);
            addToPop(child);
            if (m >= 2 && gen % packEvery == 0 && !pool.empty() && !timeUp()) {
                Sol s = pack();
                insertAll(s, 0, 2);
                improve(s);
                if (s.profit > bestProfit) record(s);
                s = educate(s, eduIters);
                addToPool(s);
                addToPop(s);
            }
            if (bestProfit > lastBest) { lastBest = bestProfit; lastBestGen = gen; }
            else if (gen - lastBestGen >= restartGens) {
                // Tri tre: giu ca the tot nhat, sinh lai phan con lai.
                int bi = 0;
                for (int i = 1; i < (int)pop.size(); i++) if (pop[i].s.profit > pop[bi].s.profit) bi = i;
                Member keep = pop[bi];
                pop.clear();
                if (keepBest) pop.push_back(keep);
                for (int tries = 0; (int)pop.size() < popSize && tries < 2 * popSize && !timeUp(); tries++)
                    addToPop(educate(construct(), eduIters / 2));
                lastBestGen = gen;
            }
        }
        generations = gen;
    }
    long long generations = 0;
};

int main(int argc, char** argv) {
    std::string inst, out, logPath, dec = "auto";
    int m = -1, popSize = 8, eduIters = 400;
    u64 seed = 42;
    double timeLimit = 55.0;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        bool has = i + 1 < argc;
        if (a == "-m" && has) m = atoi(argv[++i]);
        else if (a == "--seed" && has) seed = strtoull(argv[++i], nullptr, 10);
        else if (a == "--time" && has) timeLimit = atof(argv[++i]);
        else if (a == "--out" && has) out = argv[++i];
        else if (a == "--log" && has) logPath = argv[++i];
        else if (a == "--decimals" && has) dec = argv[++i];
        else if (a == "--pop" && has) popSize = atoi(argv[++i]);
        else if (a == "--edu" && has) eduIters = atoi(argv[++i]);
        else if (inst.empty() && a[0] != '-') inst = a;
        else { fprintf(stderr, "Tham so khong hop le: %s\n", a.c_str()); return 2; }
    }
    if (inst.empty() || m < 1 || popSize < 2 || eduIters < 2) {
        fprintf(stderr, "Dung: memetic <instance> -m <so xe> [--seed S] [--time giay] [--out file] [--log file.csv]\n"
                        "               [--decimals auto|exact|K] [--pop P] [--edu so vong LNS moi ca the]\n");
        return 2;
    }
    auto t0 = std::chrono::steady_clock::now();
    int d = dec == "auto" ? autoDecimals(inst) : dec == "exact" ? -1 : atoi(dec.c_str());
    Instance I;
    std::string err;
    if (!loadInstance(inst, d, I, err)) { fprintf(stderr, "Loi: %s\n", err.c_str()); return 2; }
    fprintf(stderr, "n=%d m=%d Tmax=%.3f decimals=%s seed=%llu time=%.1fs\n", I.n, m, (double)I.tmax / SCALE,
            d < 0 ? "exact" : std::to_string(d).c_str(), seed, timeLimit);

    Memetic M(I, m, seed);
    if (const char* e = getenv("RUINFRAC")) M.ruinFrac = atof(e);
    if (const char* e = getenv("SEGFRAC")) M.segFrac = atof(e);
    if (const char* e = getenv("TEMP")) M.tempFactor = atof(e);
    if (const char* e = getenv("PACK")) M.packEvery = atoi(e);
    if (const char* e = getenv("RESTART")) M.restartGens = atoi(e);
    if (const char* e = getenv("TWOOPT")) M.useTwoOptStar = atoi(e);
    if (const char* e = getenv("RICHPOOL")) M.richPool = atoi(e);
    if (const char* e = getenv("KEEPBEST")) M.keepBest = atoi(e);
    if (const char* e = getenv("TIEPROB")) M.tieProb = atof(e);
    M.t0 = t0; M.timeLimit = timeLimit; M.outPath = out; M.popSize = popSize; M.eduIters = eduIters;
    if (!logPath.empty()) { M.log.open(logPath); M.log << "time_s,profit\n"; }
    if (!out.empty()) { std::ofstream o(out); }          // luon co file nghiem (rong van hop le)
    M.run();
    if (out.empty()) fputs(formatSolution(M.best).c_str(), stdout);
    fprintf(stderr, "profit=%lld best_time=%.3fs generations=%lld lns_iters=%lld total=%.2fs\n",
            std::max(0LL, M.bestProfit), M.bestTime, M.generations, M.lnsIters, M.elapsed());
    return 0;
}
