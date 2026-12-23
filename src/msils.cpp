// MS-ILS cho TOPTW: cai dat lai theo mo ta trong Amarouche, Guibadj, Chaalal, Moukrim (2020),
// "Effective neighborhood search with optimal splitting and adaptive memory for the team
// orienteering problem with time windows", Computers & Operations Research 123, 105039.
// Day KHONG phai ma nguon cua tac gia. Cac cho bai bao khong noi ro duoc ghi chu "GIA DINH".
//
// Cau truc (Algorithm 1 cua bai bao):
//   khoi tao bo nho M bang BIA + pha song song (Algorithm 2)
//   lap: dung giant tour tu M -> split toi uu -> iterILS lan [xoay vong, split, local search,
//        cap nhat M] ; dung khi itermax vong lien tiep khong them duoc tuyen moi vao M.
#include <chrono>
#include <cstring>
#include <random>
#include "toptw.hpp"

struct Route {
    std::vector<int> seq;
    std::vector<T> start, wait, maxShift;
    T endArr = 0;     // thoi diem ve depot
    T travel = 0;     // tong thoi gian di chuyen
};

struct Sol {
    std::vector<Route> R;
    std::vector<char> visited;
    long long profit = 0;
    T travel() const { T s = 0; for (auto& r : R) s += r.travel; return s; }
    T duration() const { T s = 0; for (auto& r : R) s += r.endArr; return s; }
};

struct MemRoute {
    std::vector<int> seq;
    long long p;      // loi nhuan cua nghiem chua tuyen nay
    T dur;            // tong thoi luong cua nghiem do
};

struct Params {
    double alphaLo = 1.8, alphaHi = 2.8;   // tham so dieu khien cua BIA
    double dmaxFrac = 0.25;                // Dmax = 0.25 * so khach dang phuc vu
    int memMult = 80;                      // SizeM = 80 * m
    int iterInit = 1000;
    double iterMaxMult = 2;                // itermax = 2 * n / m
    int iterILS = 4;
};

struct MSILS {
    const Instance& I;
    int m, n;
    Params P;
    std::mt19937_64 rng;
    std::vector<int> cand;            // khach hang co the phuc vu duoc
    std::vector<MemRoute> M;
    size_t memCap;
    std::vector<int> order;           // giant tour gan nhat, dung de xep thu tu khach chua phuc vu
    std::chrono::steady_clock::time_point t0;
    double timeLimit;
    long long lsCalls = 0, starts = 0;

    // bo dem cho BIA
    std::vector<T> bs;                // bs[k*m + r] = do dich nho nhat khi chen k vao tuyen r, -1 neu khong chen duoc
    std::vector<int> bp;
    std::vector<double> pw;
    std::vector<int> un;

    MSILS(const Instance& inst, int m_, unsigned long long seed, const Params& p, double tl,
          std::chrono::steady_clock::time_point start)
        : I(inst), m(m_), n(inst.n), P(p), rng(seed), t0(start), timeLimit(tl) {
        for (int k = 1; k <= n; k++) {
            T st = std::max(I.open[k], I.open[0] + I.d(0, k));
            if (I.profit[k] > 0 && st <= I.close[k] && st + I.serv[k] + I.d(k, 0) <= I.tmax) cand.push_back(k);
        }
        memCap = (size_t)P.memMult * m;
        bs.assign((size_t)(n + 1) * m, -1);
        bp.assign((size_t)(n + 1) * m, -1);
        pw.assign(n + 1, 1.0);
    }

    double elapsed() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
    bool timeUp() const { return elapsed() >= timeLimit; }
    int rnd(int k) { return (int)(rng() % (unsigned long long)k); }

    // ---------------------------------------------------------------- tuyen
    void recompute(Route& r) const {
        size_t sz = r.seq.size();
        r.start.resize(sz); r.wait.resize(sz); r.maxShift.resize(sz);
        T t = I.open[0], tr = 0;
        int prev = 0;
        for (size_t p = 0; p < sz; p++) {
            int c = r.seq[p];
            T arr = t + I.d(prev, c);
            tr += I.d(prev, c);
            r.start[p] = std::max(I.open[c], arr);
            r.wait[p] = r.start[p] - arr;
            t = r.start[p] + I.serv[c];
            prev = c;
        }
        r.endArr = t + I.d(prev, 0);
        r.travel = tr + I.d(prev, 0);
        T slack = I.tmax - r.endArr;
        for (size_t p = sz; p-- > 0;) {
            r.maxShift[p] = std::min(I.close[r.seq[p]] - r.start[p], slack);
            slack = r.wait[p] + r.maxShift[p];
        }
    }

    // Kiem tra kha thi cua mot day khach; tra ve thoi gian di chuyen qua tr.
    bool simulate(const std::vector<int>& seq, T& tr) const {
        T t = I.open[0];
        tr = 0;
        int prev = 0;
        for (int c : seq) {
            T st = std::max(I.open[c], t + I.d(prev, c));
            if (st > I.close[c]) return false;
            tr += I.d(prev, c);
            t = st + I.serv[c];
            prev = c;
        }
        tr += I.d(prev, 0);
        return t + I.d(prev, 0) <= I.tmax;
    }

    Sol emptySol() const {
        Sol s;
        s.R.resize(m);
        s.visited.assign(n + 1, 0);
        for (auto& r : s.R) recompute(r);
        return s;
    }

    // ---------------------------------------------------------------- BIA (muc 4.2)
    void evalBest(const Route& r, int k, T& bestShift, int& bestPos) const {
        bestShift = -1; bestPos = -1;
        int sz = (int)r.seq.size();
        // Cat tia khong doi ket qua: start + maxShift tang dan theo vi tri, nen bo qua cac vi tri ma khach
        // dung sau khong the lui toi open[k] + serv[k]; dung khi thoi diem roi khach truoc da qua close[k].
        T need = I.open[k] + I.serv[k];
        int lo = 0, hi = sz;
        while (lo < hi) {
            int mid = (lo + hi) / 2;
            if (r.start[mid] + r.maxShift[mid] >= need) hi = mid; else lo = mid + 1;
        }
        for (int p = lo; p <= sz; p++) {
            int prev = p ? r.seq[p - 1] : 0;
            int next = p < sz ? r.seq[p] : 0;
            T dep = p ? r.start[p - 1] + I.serv[prev] : I.open[0];
            if (dep > I.close[k]) break;
            T st = std::max(I.open[k], dep + I.d(prev, k));
            if (st > I.close[k]) continue;
            T shift = st + I.serv[k] + I.d(k, next) - (dep + I.d(prev, next));
            T slack = p < sz ? r.wait[p] + r.maxShift[p] : I.tmax - r.endArr;
            if (shift > slack) continue;
            if (bestPos < 0 || shift < bestShift) { bestShift = shift; bestPos = p; }
        }
    }

    // Chen lap lai khach co z = Shift / profit^alpha nho nhat. onlyRoute >= 0: chi chen vao tuyen do.
    // GIA DINH: alpha duoc rut ngau nhien deu trong [1.8, 2.8] o moi lan goi BIA.
    void bia(Sol& s, int onlyRoute = -1) {
        double alpha = P.alphaLo + (P.alphaHi - P.alphaLo) * (double)(rng() >> 11) / 9007199254740992.0;
        un.clear();
        for (int k : cand) if (!s.visited[k]) { un.push_back(k); pw[k] = std::pow((double)I.profit[k], alpha); }
        int r0 = onlyRoute >= 0 ? onlyRoute : 0, r1 = onlyRoute >= 0 ? onlyRoute + 1 : m;
        for (int k : un)
            for (int r = r0; r < r1; r++) evalBest(s.R[r], k, bs[(size_t)k * m + r], bp[(size_t)k * m + r]);
        for (;;) {
            double bz = 0;
            int bi = -1, br = -1;
            for (int i = 0; i < (int)un.size(); i++) {
                int k = un[i];
                for (int r = r0; r < r1; r++) {
                    if (bp[(size_t)k * m + r] < 0) continue;
                    double z = (double)bs[(size_t)k * m + r] / pw[k];
                    if (bi < 0 || z < bz) { bz = z; bi = i; br = r; }
                }
            }
            if (bi < 0) return;
            int k = un[bi];
            Route& r = s.R[br];
            r.seq.insert(r.seq.begin() + bp[(size_t)k * m + br], k);
            recompute(r);
            s.visited[k] = 1;
            s.profit += I.profit[k];
            un[bi] = un.back(); un.pop_back();
            for (int k2 : un) evalBest(r, k2, bs[(size_t)k2 * m + br], bp[(size_t)k2 * m + br]);
        }
    }

    // Go q khach lien tiep cua tuyen r, bat dau tu vi tri start mod size, vong lai dau tuyen.
    void removeSeq(Sol& s, int ri, long long start, int q) {
        Route& r = s.R[ri];
        int sz = (int)r.seq.size();
        if (!sz) return;
        int cnt = std::min(q, sz), from = (int)(start % sz);
        std::vector<int> keep;
        for (int p = 0; p < sz; p++) {
            int off = (p - from + sz) % sz;
            if (off < cnt) { s.visited[r.seq[p]] = 0; s.profit -= I.profit[r.seq[p]]; }
            else keep.push_back(r.seq[p]);
        }
        r.seq.swap(keep);
        recompute(r);
    }

    // ---------------------------------------------------------------- bo nho thich nghi (muc 4.3)
    // Tra ve true neu co tuyen moi duoc them vao M.
    // GIA DINH: tuyen trung lap khong duoc them lai; khi M day, tuyen moi chi vao neu nhan (loi nhuan,
    // thoi luong) cua no tot hon han tuyen yeu nhat.
    bool updateMemory(const Sol& s) {
        bool added = false;
        long long p = s.profit;
        T dur = s.duration();
        for (auto& r : s.R) {
            if (r.seq.empty()) continue;
            bool dup = false;
            for (auto& e : M)
                if (e.seq == r.seq) {
                    if (p > e.p || (p == e.p && dur < e.dur)) { e.p = p; e.dur = dur; }
                    dup = true;
                    break;
                }
            if (dup) continue;
            if (M.size() < memCap) { M.push_back({r.seq, p, dur}); added = true; continue; }
            size_t w = 0;
            for (size_t i = 1; i < M.size(); i++)
                if (M[i].p < M[w].p || (M[i].p == M[w].p && M[i].dur > M[w].dur)) w = i;
            if (p > M[w].p || (p == M[w].p && dur < M[w].dur)) { M[w] = {r.seq, p, dur}; added = true; }
        }
        return added;
    }

    // ---------------------------------------------------------------- giant tour (muc 4.4)
    // Chon toi da m tuyen khong trung khach tu M bang roulette (trong so = loi nhuan cua nghiem chua
    // tuyen), noi theo thu tu ngau nhien, rai khach con lai vao dau, cuoi hoac giua cac tuyen.
    std::vector<int> constructGiantTour() {
        std::vector<int> alive(M.size());
        for (size_t i = 0; i < M.size(); i++) alive[i] = (int)i;
        std::vector<char> used(n + 1, 0);
        std::vector<int> chosen;
        while ((int)chosen.size() < m && !alive.empty()) {
            double tot = 0;
            for (int i : alive) tot += (double)M[i].p;
            double x = tot * (double)(rng() >> 11) / 9007199254740992.0;
            int pick = alive.back();
            for (int i : alive) { x -= (double)M[i].p; if (x < 0) { pick = i; break; } }
            chosen.push_back(pick);
            for (int c : M[pick].seq) used[c] = 1;
            std::vector<int> rest;
            for (int i : alive) {
                bool conflict = false;
                for (int c : M[i].seq) if (used[c]) { conflict = true; break; }
                if (!conflict) rest.push_back(i);
            }
            alive.swap(rest);
        }
        std::shuffle(chosen.begin(), chosen.end(), rng);
        std::vector<std::vector<int>> gaps(chosen.size() + 1);
        for (int k : cand) if (!used[k]) gaps[rnd((int)gaps.size())].push_back(k);
        std::vector<int> tour;
        for (size_t g = 0; g < gaps.size(); g++) {
            std::shuffle(gaps[g].begin(), gaps[g].end(), rng);
            tour.insert(tour.end(), gaps[g].begin(), gaps[g].end());
            if (g < chosen.size()) tour.insert(tour.end(), M[chosen[g]].seq.begin(), M[chosen[g]].seq.end());
        }
        return tour;
    }

    // Noi cac tuyen roi them khach chua phuc vu vao cuoi (muc 4.6.4).
    // GIA DINH: khach chua phuc vu giu thu tu tuong doi cua giant tour gan nhat.
    std::vector<int> concat(const Sol& s) const {
        std::vector<int> tour;
        for (auto& r : s.R) tour.insert(tour.end(), r.seq.begin(), r.seq.end());
        for (int c : order) if (!s.visited[c]) tour.push_back(c);
        return tour;
    }

    // ---------------------------------------------------------------- split (muc 4.5)
    // Tuyen bao hoa bat dau tai vi tri i: keo dai chung nao con kha thi. Tra ve vi tri cuoi (bao gom).
    int saturate(const std::vector<int>& tour, int i, long long& prof) const {
        T t = I.open[0];
        int prev = 0, j = i, N = (int)tour.size();
        prof = 0;
        for (; j < N; j++) {
            int c = tour[j];
            T st = std::max(I.open[c], t + I.d(prev, c));
            if (st > I.close[c] || st + I.serv[c] + I.d(c, 0) > I.tmax) break;
            t = st + I.serv[c];
            prof += I.profit[c];
            prev = c;
        }
        return j - 1;
    }

    Sol buildSol(const std::vector<int>& tour, const std::vector<std::pair<int, int>>& seg) const {
        Sol s = emptySol();
        for (size_t k = 0; k < seg.size(); k++) {
            Route& r = s.R[k];
            r.seq.assign(tour.begin() + seg[k].first, tour.begin() + seg[k].second + 1);
            for (int c : r.seq) { s.visited[c] = 1; s.profit += I.profit[c]; }
            recompute(r);
        }
        return s;
    }

    // Split toi uu: chon toi da m tuyen bao hoa roi nhau co tong loi nhuan lon nhat (quy hoach dong
    // tren do thi khoang, O(m n) sau khi da trich cac tuyen bao hoa).
    Sol optSplit(const std::vector<int>& tour) const {
        int N = (int)tour.size();
        std::vector<int> end(N);
        std::vector<long long> prof(N);
        for (int i = 0; i < N; i++) end[i] = saturate(tour, i, prof[i]);
        std::vector<long long> f((size_t)(m + 1) * (N + 1), 0);
        auto F = [&](int k, int i) -> long long& { return f[(size_t)k * (N + 1) + i]; };
        for (int k = 1; k <= m; k++)
            for (int i = N - 1; i >= 0; i--) {
                long long skip = F(k, i + 1);
                long long take = end[i] >= i ? prof[i] + F(k - 1, end[i] + 1) : -1;
                F(k, i) = std::max(skip, take);
            }
        std::vector<std::pair<int, int>> seg;
        int k = m, i = 0;
        while (k > 0 && i < N) {
            if (F(k, i) == F(k, i + 1)) { i++; continue; }
            seg.push_back({i, end[i]});
            i = end[i] + 1;
            k--;
        }
        return buildSol(tour, seg);
    }

    // Split tham lam: cat m tuyen bao hoa lien tiep tu dau giant tour.
    long long greedySplit(const std::vector<int>& tour, std::vector<std::pair<int, int>>* seg = nullptr) const {
        int N = (int)tour.size(), i = 0;
        long long total = 0, p;
        for (int k = 0; k < m && i < N; k++) {
            int e = saturate(tour, i, p);
            if (e < i) { i++; k--; continue; }   // khong xay ra voi khach trong cand, de phong
            if (seg) seg->push_back({i, e});
            total += p;
            i = e + 1;
        }
        return total;
    }

    // ---------------------------------------------------------------- lan can tren giant tour (muc 4.6.1)
    // GIA DINH: voi mot khach chon ngau nhien, thu moi vi tri dich theo thu tu ngau nhien va nhan nuoc
    // di dau tien lam tang loi nhuan (danh gia bang split tham lam).
    bool gtMove(Sol& s, bool swapMove) {
        std::vector<int> tour = concat(s);
        int N = (int)tour.size();
        if (N < 2) return false;
        int a = rnd(N), off = rnd(N);
        std::vector<int> t2;
        for (int step = 0; step < N; step++) {
            int b = (off + step) % N;
            if (b == a) continue;
            t2 = tour;
            if (swapMove) std::swap(t2[a], t2[b]);
            else {
                int c = t2[a];
                t2.erase(t2.begin() + a);
                t2.insert(t2.begin() + b, c);
            }
            if (greedySplit(t2) > s.profit) {
                std::vector<std::pair<int, int>> seg;
                greedySplit(t2, &seg);
                s = buildSol(t2, seg);
                order = t2;
                return true;
            }
        }
        return false;
    }

    // ---------------------------------------------------------------- lan can tren tuyen (muc 4.6.2)
    // Or-opt: doi cho mot doan 1 hoac 2 khach trong cung tuyen, giu thu tu, neu giam thoi gian di chuyen.
    bool orOpt(Sol& s) {
        std::vector<int> ns;
        for (auto& r : s.R) {
            int sz = (int)r.seq.size();
            for (int len = 1; len <= 2; len++)
                for (int a = 0; a + len <= sz; a++)
                    for (int b = 0; b + len <= sz; b++) {
                        if (b == a) continue;
                        ns = r.seq;
                        ns.erase(ns.begin() + a, ns.begin() + a + len);
                        ns.insert(ns.begin() + b, r.seq.begin() + a, r.seq.begin() + a + len);
                        T tr;
                        if (simulate(ns, tr) && tr < r.travel) {
                            r.seq = ns;
                            recompute(r);
                            return true;
                        }
                    }
        }
        return false;
    }

    // 2-opt*: doi duoi cua hai tuyen neu giam tong thoi gian di chuyen.
    bool twoOptStar(Sol& s) {
        std::vector<int> nu, nv;
        for (int u = 0; u < m; u++)
            for (int v = u + 1; v < m; v++) {
                Route& a = s.R[u];
                Route& b = s.R[v];
                int su = (int)a.seq.size(), sv = (int)b.seq.size();
                T old = a.travel + b.travel;
                for (int i = 0; i <= su; i++)
                    for (int j = 0; j <= sv; j++) {
                        if ((i == su && j == sv) || (i == 0 && j == 0)) continue;
                        nu.assign(a.seq.begin(), a.seq.begin() + i);
                        nu.insert(nu.end(), b.seq.begin() + j, b.seq.end());
                        nv.assign(b.seq.begin(), b.seq.begin() + j);
                        nv.insert(nv.end(), a.seq.begin() + i, a.seq.end());
                        T t1, t2;
                        if (!simulate(nu, t1) || t1 >= old) continue;
                        if (!simulate(nv, t2) || t1 + t2 >= old) continue;
                        a.seq = nu; b.seq = nv;
                        recompute(a); recompute(b);
                        return true;
                    }
            }
        return false;
    }

    // Go ngau nhien d khach, d ngau nhien trong [1, Dmax], roi chen lai bang BIA.
    bool randomRR(Sol& s) {
        std::vector<std::pair<int, int>> pos;
        for (int r = 0; r < m; r++)
            for (int p = 0; p < (int)s.R[r].seq.size(); p++) pos.push_back({r, s.R[r].seq[p]});
        if (pos.empty()) return false;
        int dmax = std::max(1, (int)(P.dmaxFrac * (double)pos.size()));
        int d = 1 + rnd(dmax);
        Sol old = s;
        std::shuffle(pos.begin(), pos.end(), rng);
        std::vector<char> touched(m, 0);
        for (int i = 0; i < d; i++) {
            Route& r = s.R[pos[i].first];
            r.seq.erase(std::find(r.seq.begin(), r.seq.end(), pos[i].second));
            s.visited[pos[i].second] = 0;
            s.profit -= I.profit[pos[i].second];
            touched[pos[i].first] = 1;
        }
        for (int r = 0; r < m; r++) if (touched[r]) recompute(s.R[r]);
        bia(s);
        if (s.profit > old.profit) return true;
        s = old;
        return false;
    }

    // Go mot doan q khach cua mot tuyen roi chen lai vao chinh tuyen do; lan luot tung tuyen.
    bool sequentialRR(Sol& s) {
        for (int r = 0; r < m; r++) {
            int sz = (int)s.R[r].seq.size();
            long long start = 0;
            int q = 1, covered = 0;
            while (covered < sz) {
                Sol old = s;
                removeSeq(s, r, start, q);
                bia(s, r);
                if (s.profit > old.profit) return true;
                s = old;
                covered += q; start += q; q++;
            }
        }
        return false;
    }

    // Go dong thoi mot doan q khach o moi tuyen roi chen lai bang BIA tren ca nghiem.
    bool parallelRR(Sol& s) {
        int maxsz = 0;
        for (auto& r : s.R) maxsz = std::max(maxsz, (int)r.seq.size());
        long long start = 0;
        int q = 1, covered = 0;
        while (covered < maxsz) {
            Sol old = s;
            for (int r = 0; r < m; r++) removeSeq(s, r, start, q);
            bia(s);
            if (s.profit > old.profit) return true;
            s = old;
            covered += q; start += q; q++;
        }
        return false;
    }

    // ---------------------------------------------------------------- local search (muc 4.6.3)
    // Moi buoc chon ngau nhien mot lan can con hoat dong; lan can that bai bi tat cho den khi mot lan
    // can khac cai thien nghiem. Ket thuc bang split toi uu tren giant tour noi tu nghiem.
    void localSearch(Sol& s) {
        lsCalls++;
        const int NOPS = 7;
        bool active[NOPS];
        std::fill(active, active + NOPS, true);
        int nActive = NOPS;
        while (nActive > 0 && !timeUp()) {
            int pick = rnd(nActive), op = 0;
            for (int i = 0; i < NOPS; i++) if (active[i] && pick-- == 0) { op = i; break; }
            bool ok = false;
            switch (op) {
                case 0: ok = gtMove(s, false); break;
                case 1: ok = gtMove(s, true); break;
                case 2: ok = orOpt(s); break;
                case 3: ok = twoOptStar(s); break;
                case 4: ok = randomRR(s); break;
                case 5: ok = sequentialRR(s); break;
                case 6: ok = parallelRR(s); break;
            }
            if (ok) { std::fill(active, active + NOPS, true); nActive = NOPS; }
            else { active[op] = false; nActive--; }
        }
        std::vector<int> tour = concat(s);
        Sol s2 = optSplit(tour);
        if (s2.profit > s.profit) { s = s2; order = tour; }
    }

    // ---------------------------------------------------------------- khoi tao bo nho (Algorithm 2)
    template <class OnSol>
    Sol initializeMemory(OnSol&& onSol) {
        Sol s = emptySol();
        bia(s);
        updateMemory(s);
        Sol best = s;
        onSol(s);
        int iter = 0, q = 1;
        long long start = 0;
        while (iter < P.iterInit && !timeUp()) {
            for (int r = 0; r < m; r++) removeSeq(s, r, start, q);
            bia(s);
            updateMemory(s);
            if (s.profit > best.profit) { best = s; onSol(s); iter = 0; q = 0; }
            else iter++;
            start += q;
            q++;
            int maxsz = 0;
            for (auto& r : s.R) maxsz = std::max(maxsz, (int)r.seq.size());
            if (q >= std::max(2, maxsz / 2)) q = 1;
        }
        return best;
    }

    // ---------------------------------------------------------------- vong chinh (Algorithm 1)
    // Tra ve true neu dung vi tieu chi itermax, false neu het thoi gian.
    template <class OnSol>
    bool run(OnSol&& onSol) {
        M.clear();
        order = cand;
        std::shuffle(order.begin(), order.end(), rng);
        initializeMemory(onSol);
        int itermax = std::max(1, (int)(P.iterMaxMult * (double)n / (double)m));
        int iter = 0;
        while (iter < itermax) {
            if (timeUp()) return false;
            starts++;
            bool added = false;
            std::vector<int> tour = constructGiantTour();
            Sol s = optSplit(tour);
            for (int j = 0; j < P.iterILS && !timeUp(); j++) {
                std::vector<int> t2 = tour;
                if (t2.size() > 1) std::rotate(t2.begin(), t2.begin() + rnd((int)t2.size()), t2.end());
                Sol s2 = optSplit(t2);
                order = t2;
                localSearch(s2);
                if (updateMemory(s2)) added = true;
                onSol(s2);
                if (s2.profit > s.profit) { tour = concat(s2); s = s2; }
            }
            iter = added ? 0 : iter + 1;
        }
        return true;
    }
};

static bool writeFile(const std::string& path, const std::string& text) {
    std::string tmp = path + ".tmp";
    { std::ofstream o(tmp); if (!o) return false; o << text; if (!o.flush()) return false; }
    return rename(tmp.c_str(), path.c_str()) == 0;
}

int main(int argc, char** argv) {
    std::string inst, out, logPath, dec = "auto", stop = "paper";
    int m = -1;
    unsigned long long seed = 42;
    double timeLimit = 55.0;
    Params P;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        bool has = i + 1 < argc;
        if (a == "-m" && has) m = atoi(argv[++i]);
        else if (a == "--seed" && has) seed = strtoull(argv[++i], nullptr, 10);
        else if (a == "--time" && has) timeLimit = atof(argv[++i]);
        else if (a == "--out" && has) out = argv[++i];
        else if (a == "--log" && has) logPath = argv[++i];
        else if (a == "--decimals" && has) dec = argv[++i];
        else if (a == "--stop" && has) stop = argv[++i];
        else if (a == "--iter-max" && has) P.iterMaxMult = atof(argv[++i]);
        else if (a == "--iter-ils" && has) P.iterILS = atoi(argv[++i]);
        else if (a == "--mem" && has) P.memMult = atoi(argv[++i]);
        else if (a == "--iter-init" && has) P.iterInit = atoi(argv[++i]);
        else if (inst.empty() && a[0] != '-') inst = a;
        else { fprintf(stderr, "Tham so khong hop le: %s\n", a.c_str()); return 2; }
    }
    if (inst.empty() || m < 1 || (stop != "paper" && stop != "restart")) {
        fprintf(stderr, "Dung: msils <instance> -m <so xe> [--seed S] [--time giay] [--out file] [--log file.csv]\n"
                        "             [--decimals auto|exact|K] [--stop paper|restart]\n"
                        "             [--iter-max 2] [--iter-ils 4] [--mem 80] [--iter-init 1000]\n"
                        "  --stop paper   : dung theo tieu chi itermax cua bai bao (hoac khi het --time)\n"
                        "  --stop restart : khi dat itermax thi chay lai tu dau, giu nghiem tot nhat, den het --time\n"
                        "  --iter-max K   : itermax = K * n / m ;  --mem K : SizeM = K * m\n");
        return 2;
    }
    auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    int d = dec == "auto" ? autoDecimals(inst) : dec == "exact" ? -1 : atoi(dec.c_str());
    Instance I;
    std::string err;
    if (!loadInstance(inst, d, I, err)) { fprintf(stderr, "Loi: %s\n", err.c_str()); return 2; }
    fprintf(stderr, "n=%d m=%d Tmax=%.3f decimals=%s seed=%llu time=%.1fs stop=%s itermax=%gn/m iterILS=%d SizeM=%dm\n",
            I.n, m, (double)I.tmax / SCALE, d < 0 ? "exact" : std::to_string(d).c_str(), seed, timeLimit,
            stop.c_str(), P.iterMaxMult, P.iterILS, P.memMult);

    std::ofstream log;
    if (!logPath.empty()) { log.open(logPath); log << "time_s,profit\n"; }

    MSILS S(I, m, seed, P, timeLimit, t0);
    std::vector<std::vector<int>> best(m);
    long long bestProfit = -1;
    double bestTime = 0;

    // Luu nghiem tot nhat ngay khi tim thay, sau khi checker noi bo xac nhan hop le.
    auto onSol = [&](const Sol& s) {
        if (s.profit <= bestProfit) return;
        std::vector<std::vector<int>> r;
        for (auto& x : s.R) r.push_back(x.seq);
        long long p;
        if (!verify(I, r, m, p, err) || p != s.profit) {
            fprintf(stderr, "LOI NOI BO: nghiem khong hop le (%s), bo qua\n", err.c_str());
            return;
        }
        best = r; bestProfit = p; bestTime = elapsed();
        if (log.is_open()) log << bestTime << ',' << p << std::endl;
        if (!out.empty() && !writeFile(out, formatSolution(best)))
            fprintf(stderr, "Canh bao: khong ghi duoc %s\n", out.c_str());
    };

    int runs = 0;
    double firstStop = -1;
    for (;;) {
        bool converged = S.run(onSol);
        runs++;
        if (converged && firstStop < 0) firstStop = elapsed();
        if (!converged || stop == "paper" || elapsed() >= timeLimit) break;
    }

    if (out.empty()) fputs(formatSolution(best).c_str(), stdout);
    fprintf(stderr, "profit=%lld best_time=%.3fs runs=%d starts=%lld ls_calls=%lld first_stop=%.2fs total=%.2fs\n",
            bestProfit, bestTime, runs, S.starts, S.lsCalls, firstStop, elapsed());
    return 0;
}
