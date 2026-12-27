// Thuat toan Memetic cho TOPTW.
//  - Quan the nho cac nghiem kha thi, khong trung tap khach.
//  - Lai ghep: theo tuyen (m >= 2) hoac cat theo thoi gian (ghep dau tuyen cua A voi duoi tuyen cua B).
//  - Giao duc (education): LNS pha/dung lai voi tieu chi chap nhan mo phong luyen kim, kem
//    tim kiem cuc bo: Replace, Or-opt/2-opt trong tuyen, Relocate giua cac tuyen.
//  - Quy hoach dong tren tung tuyen khi co nghiem tot nhat moi: chon day con loi ich lon nhat tu khach
//    cua tuyen xen voi cac khach chua phuc vu o gan.
//  - Kho tuyen + ghep tuyen: chon m tuyen roi nhau co tong loi ich lon nhat bang nhanh can,
//    voi can tren va thu tu duyet lay tu noi long Lagrange.
//  - Chay theo pha: moi pha la mot quan the moi; khi tri tre thi luu ca the tot nhat va kho tuyen,
//    roi bat dau pha moi. Cuoi cung gop ca the tinh hoa va kho tuyen cua moi pha.
// Moi toan tu chi sinh nghiem kha thi; nghiem tot nhat duoc checker noi bo xac nhan truoc khi ghi.
#include <chrono>
#include <climits>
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
    // Theo vi tri chen p (0..sz): thoi diem roi khach truoc, do tre cho phep, do dai canh (truoc, sau).
    std::vector<T> dep, slk, leg;
    T endArr = 0;
    T maxSlack = 0;              // do tre lon nhat co the chen vao mot vi tri bat ky cua tuyen
    int minProfit = 0;           // loi ich nho nhat trong tuyen
    bool lsDone = false;         // durationLS da chay het tren noi dung hien tai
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
    // Bo nho dem cho Replace theo (khach, o tuyen): loi ich tang them tot nhat va vi tri.
    std::vector<u64> rVer;
    std::vector<int> rPos, rGain;
    // Cap tuyen (theo phien ban) da duoc relocate / 2-opt* quet het ma khong cai thien.
    struct PairKey { u64 a = 0, b = 0; };
    std::vector<PairKey> relMemo, optMemo;
    T triSlack = 2;              // d(i,k)+d(k,j)-d(i,j) > -triSlack (do cat chu so thap phan)

    // tham so
    int popSize = 8, eduIters = 400, packEvery = 3;
    double ruinFrac = 0.1, segFrac = 0.25;
    double tempFactor = 1.0;     // nhiet do dau = tempFactor * loi ich trung binh; dat theo kich thuoc instance trong ham khoi tao
    bool useTwoOptStar = true, richPool = true;
    double bigRuinProb = 0.1, bigRuinFrac = 0.3;   // thinh thoang pha manh de thoat cuc tri dia phuong
    double finalFrac = 0.75;     // tu moc nay (ti le thoi gian) gop cac ca the tinh hoa va kho tuyen cua moi pha
    double stagAlpha = 1.0, stagMinFrac = 0.04;    // pha dung khi khong cai thien lau hon max(min, alpha * thoi gian da can)
    bool lazyInsert = true;      // danh gia luoi trong insertAll
    bool poolReset = true;       // moi pha dung kho tuyen rieng
    int replMode = 2;            // Replace trong vong LNS: 0 khong, 1 luon luon, 2 chi khi nghiem moi gan bang nghiem hien tai
    long long replSlack = 0;
    int dpMode = 2;              // 0: tat; 1: quy hoach dong tren tuyen khi co nghiem tot nhat moi; 2: them trong improve
    int dpCand = 16, dpEvery = 8;
    int stealEvery = 8;          // > 0: xac suat 1/stealEvery thu stealMove trong improve
    double stealPenalty = 2.0;
    long long dpCalls = 0, dpHits = 0;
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
        rVer.assign(cVer.size(), 0); rPos.assign(cVer.size(), -1); rGain.assign(cVer.size(), 0);
        relMemo.assign(1 << 14, PairKey()); optMemo.assign(1 << 14, PairKey());
        if (inst.decimals >= 0) { T u = SCALE; for (int k = 0; k < inst.decimals; k++) u /= 10; triSlack = 2 * u; }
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
        // Instance nho hop voi nhiet do thap, instance lon can nhiet do cao: 0,3 voi n <= 100, tang deu den 1,0 voi n >= 200.
        replSlack = (long long)(2 * avgProfit);
        tempFactor = std::min(1.0, std::max(0.3, 0.3 + 0.7 * (I.n - 100) / 100.0));
    }

    static size_t pairSlot(u64 a, u64 b) { return (size_t)(((a * 0x9E3779B97F4A7C15ULL) ^ (b * 0xC2B2AE3D27D4EB4FULL)) >> 50); }
    static bool memoHit(const std::vector<PairKey>& t, u64 a, u64 b) { const PairKey& e = t[pairSlot(a, b)]; return e.a == a && e.b == b; }
    static void memoPut(std::vector<PairKey>& t, u64 a, u64 b) { PairKey& e = t[pairSlot(a, b)]; e.a = a; e.b = b; }

    double elapsed() const { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); }
    bool timeUp() const { return elapsed() >= timeLimit; }

    // ---------- lich trinh tuyen ----------
    // Tra ve -1 neu tuyen kha thi; nguoc lai tra ve vi tri vi pham dau tien (sz = ve depot tre).
    int recompute(Route& r) const {
        int sz = (int)r.seq.size(), viol = -1;
        r.ver = ++verCounter;
        r.lsDone = false;
        r.start.resize(sz); r.wait.resize(sz); r.maxShift.resize(sz);
        r.dep.resize(sz + 1); r.slk.resize(sz + 1); r.leg.resize(sz + 1);
        T t = I.open[0];
        int prev = 0;
        for (int p = 0; p < sz; p++) {
            int c = r.seq[p];
            r.dep[p] = t; r.leg[p] = I.d(prev, c);
            T arr = t + r.leg[p];
            r.start[p] = std::max(I.open[c], arr);
            r.wait[p] = r.start[p] - arr;
            if (r.start[p] > I.close[c] && viol < 0) viol = p;
            t = r.start[p] + I.serv[c];
            prev = c;
        }
        r.dep[sz] = t; r.leg[sz] = I.d(prev, 0);
        r.endArr = t + r.leg[sz];
        if (r.endArr > I.tmax && viol < 0) viol = sz;
        T slack = I.tmax - r.endArr;
        r.maxSlack = slack;
        r.slk[sz] = slack;
        int mp = INT_MAX;
        for (int p = sz; p-- > 0;) {
            r.maxShift[p] = std::min(I.close[r.seq[p]] - r.start[p], slack);
            slack = r.wait[p] + r.maxShift[p];
            r.slk[p] = slack;
            if (slack > r.maxSlack) r.maxSlack = slack;
            if (I.profit[r.seq[p]] < mp) mp = I.profit[r.seq[p]];
        }
        r.minProfit = mp;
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
        const T minShiftK = I.serv[k] - triSlack;        // can duoi cua do dich khi chen k
        if (minShiftK > r.maxSlack) return -1;
        // Khach o vi tri p phai con bat dau duoc sau khi k xong; thoi diem bat dau muon nhat tang dan theo p.
        const T need = I.open[k] + I.serv[k];
        int lo = 0, hi = sz;
        while (lo < hi) {
            int mid = (lo + hi) >> 1;
            if (r.start[mid] + r.maxShift[mid] < need) lo = mid + 1; else hi = mid;
        }
        const T* dk = &I.dist[(size_t)k * (I.n + 1)];   // ma tran doi xung: d(k, x) = d(x, k)
        const T openK = I.open[k], closeK = I.close[k], servK = I.serv[k];
        const int* seq = r.seq.data();
        const T* dep = r.dep.data(); const T* slk = r.slk.data(); const T* leg = r.leg.data();
        T dPrev = dk[lo ? seq[lo - 1] : 0];
        for (int p = lo; p <= sz; p++) {
            if (dep[p] > closeK) break;                  // dep tang dan theo vi tri: cac vi tri sau cung khong duoc
            T dNext = dk[p < sz ? seq[p] : 0];
            if (minShiftK <= slk[p]) {
                T st = std::max(openK, dep[p] + dPrev);
                if (st <= closeK) {
                    T shift = st + servK + dNext - dep[p] - leg[p];
                    if (shift <= slk[p] && (bp < 0 || shift < bestShift)) { bestShift = shift; bp = p; }
                }
            }
            dPrev = dNext;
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
    // Danh gia luoi: sau moi lan chen, cac gia tri cua tuyen vua doi chi duoc danh dau la cu; mot ung vien
    // chi duoc tinh lai khi no dang dung dau. Chen them khach hau nhu chi lam tuyen chat hon, nen gia tri cu
    // la can tren kha tot. Ket thuc khi moi cap (khach, tuyen) da duoc tinh lai va khong con chen duoc.
    std::vector<int> iaU, iaPs;
    std::vector<T> iaSh;
    std::vector<double> iaRt;
    std::vector<char> iaStale;

    void insertAll(Sol& s, double noise, int alpha) {
        std::vector<int>& U = iaU;
        U.clear();
        for (int k : cand) if (!s.vis[k]) U.push_back(k);
        size_t n = U.size();
        iaSh.resize(n * m); iaPs.resize(n * m); iaRt.resize(n * m); iaStale.assign(n * m, 0);
        const T minShift = SCALE / 100;
        auto ratioOf = [&](size_t u, size_t idx) {
            if (iaPs[idx] < 0) return -1.0;
            double ratio = pw[alpha][U[u]] / (double)std::max(iaSh[idx], minShift);
            if (noise > 0) ratio *= 1.0 + noise * rng.u01();
            return ratio;
        };
        for (size_t u = 0; u < n; u++)
            for (int r = 0; r < m; r++) {
                size_t idx = u * m + r;
                iaPs[idx] = evalCached(s.R[r], r, U[u], iaSh[idx]);
                iaRt[idx] = ratioOf(u, idx);
            }
        const double* rt = iaRt.data();
        const size_t tot = n * m;
        for (;;) {
            // Tot nhat trong cac gia tri con moi, roi tinh lai moi gia tri cu co the vuot no.
            double bestRatio = 0;
            size_t bi = tot;
            const char* stale = iaStale.data();
            for (size_t x = 0; x < tot; x++) if (rt[x] > bestRatio && !stale[x]) { bestRatio = rt[x]; bi = x; }
            for (size_t x = 0; x < tot; x++) {
                if (!stale[x] || rt[x] <= bestRatio) continue;
                iaStale[x] = 0;
                iaPs[x] = evalCached(s.R[x % m], (int)(x % m), U[x / m], iaSh[x]);
                iaRt[x] = ratioOf(x / m, x);
                if (rt[x] > bestRatio) { bestRatio = rt[x]; bi = x; }
            }
            if (bi == tot) return;
            size_t bu = bi / m;
            int br = (int)(bi % m);
            int k = U[bu];
            Route& r = s.R[br];
            r.seq.insert(r.seq.begin() + iaPs[bi], k);
            recompute(r);
            s.vis[k] = 1; s.profit += I.profit[k];
            for (int q = 0; q < m; q++) iaRt[bu * m + q] = -1;
            // Chen them khach chi lam tuyen chat hon: vi tri da khong kha thi thi khong can tinh lai.
            for (size_t u = 0; u < n; u++) {
                size_t idx = u * m + br;
                if (iaRt[idx] < 0) continue;
                if (lazyInsert) iaStale[idx] = 1;
                else { iaPs[idx] = evalCached(r, br, U[u], iaSh[idx]); iaRt[idx] = ratioOf(u, idx); }
            }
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
                    if (I.profit[k] <= r.minProfit) continue;
                    size_t idx = (size_t)k * m + ri;
                    if (rVer[idx] != r.ver) {
                        int g = 0, gp = -1;
                        int sz = (int)r.seq.size();
                        const T* dk = &I.dist[(size_t)k * (I.n + 1)];
                        const T openK = I.open[k], closeK = I.close[k], servK = I.serv[k];
                        const int pk = I.profit[k];
                        // Khach sau vi tri thay the (p+1) phai con bat dau duoc sau khi k xong.
                        const T need = openK + servK;
                        int lo = 0, hi = sz;
                        while (lo < hi) {
                            int mid = (lo + hi) >> 1;
                            if (r.start[mid] + r.maxShift[mid] < need) lo = mid + 1; else hi = mid;
                        }
                        for (int p = lo > 0 ? lo - 1 : 0; p < sz; p++) {
                            if (r.dep[p] > closeK) break;
                            int gain = pk - I.profit[r.seq[p]];
                            if (gain <= g) continue;
                            T st = std::max(openK, r.dep[p] + dk[p ? r.seq[p - 1] : 0]);
                            if (st > closeK) continue;
                            if (p + 1 < sz) {
                                T newArr = st + servK + dk[r.seq[p + 1]];
                                T oldArr = r.start[p + 1] - r.wait[p + 1];
                                if (newArr - oldArr > r.slk[p + 1]) continue;
                            } else if (st + servK + dk[0] > I.tmax) continue;
                            g = gain; gp = p;
                        }
                        rVer[idx] = r.ver; rGain[idx] = g; rPos[idx] = gp;
                    }
                    if (rGain[idx] > bestGain) { bestGain = rGain[idx]; br = ri; bp = rPos[idx]; }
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
    // Thay doan vi tri [a, a+len) cua tuyen bang day seg; tra ve true neu kha thi va ve depot som hon.
    // Chi mo phong doan bi doi, roi lan tiep den khi lich trinh trung lai lich cu (khi do khong cai thien).
    bool segImproves(const Route& r, int a, const int* seg, int len) const {
        int sz = (int)r.seq.size();
        T t = r.dep[a];
        int prev = a ? r.seq[a - 1] : 0;
        for (int x = 0; x < len; x++) {
            int c = seg[x];
            t = std::max(I.open[c], t + I.d(prev, c));
            if (t > I.close[c]) return false;
            t += I.serv[c];
            prev = c;
        }
        for (int q = a + len; q < sz; q++) {
            int c = r.seq[q];
            T st = std::max(I.open[c], t + I.d(prev, c));
            if (st >= r.start[q]) return false;          // khong som hon: phan con lai khong the ve som hon
            t = st + I.serv[c];
            prev = c;
        }
        return t + I.d(prev, 0) < r.endArr;
    }

    void durationLS(Sol& s, int ri) {
        const int W = 6;
        Route& r = s.R[ri];
        if (r.lsDone) return;
        int seg[W + 1];
        for (int guard = 0; guard < 60; guard++) {
            int sz = (int)r.seq.size();
            bool imp = false;
            for (int i = 0; i < sz && !imp; i++)
                for (int j = std::max(0, i - W); j <= std::min(sz - 1, i + W) && !imp; j++) {
                    if (j == i) continue;
                    int a = std::min(i, j), len = std::abs(i - j) + 1;
                    if (j > i) { for (int x = 0; x < len - 1; x++) seg[x] = r.seq[i + 1 + x]; seg[len - 1] = r.seq[i]; }
                    else { seg[0] = r.seq[i]; for (int x = 1; x < len; x++) seg[x] = r.seq[j + x - 1]; }
                    if (segImproves(r, a, seg, len)) {
                        std::copy(seg, seg + len, r.seq.begin() + a);
                        recompute(r); imp = true;
                    }
                }
            for (int i = 0; i < sz && !imp; i++)
                for (int j = i + 1; j <= std::min(sz - 1, i + W) && !imp; j++) {
                    int len = j - i + 1;
                    for (int x = 0; x < len; x++) seg[x] = r.seq[j - x];
                    if (segImproves(r, i, seg, len)) {
                        std::copy(seg, seg + len, r.seq.begin() + i);
                        recompute(r); imp = true;
                    }
                }
            if (!imp) { r.lsDone = true; return; }
        }
    }

    // ---------- Relocate giua cac tuyen, giam tong thoi diem ve depot ----------
    void relocateInter(Sol& s) {
        std::vector<int> tmpB;
        for (int guard = 0; guard < 40; guard++) {
            bool imp = false;
            for (int a = 0; a < m && !imp; a++) {
                Route& A = s.R[a];
                bool allDone = true;
                for (int b = 0; b < m; b++) if (b != a && !memoHit(relMemo, A.ver, s.R[b].ver)) { allDone = false; break; }
                if (allDone) continue;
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
                        if (memoHit(relMemo, A.ver, B.ver)) continue;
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
            if (!imp) {
                for (int a = 0; a < m; a++) for (int b = 0; b < m; b++) if (a != b) memoPut(relMemo, s.R[a].ver, s.R[b].ver);
                return;
            }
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
                    if (memoHit(optMemo, A.ver, B.ver)) continue;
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
            if (!imp) {
                for (int a = 0; a < m; a++) for (int b = a + 1; b < m; b++) memoPut(optMemo, s.R[a].ver, s.R[b].ver);
                return;
            }
        }
    }

    // ---------- quy hoach dong tren mot tuyen ----------
    // Tron cac khach chua phuc vu o gan vao day khach cua tuyen (moi khach dat vao khe co duong vong nho nhat),
    // roi tim day con co loi ich lon nhat ma van kha thi. Nhan (thoi diem roi khach, loi ich) duoc loc Pareto.
    // Mot lan goi co the bo vai khach va them vai khach khac cung luc, dieu ma pha - dung lai tham lam it khi lam duoc.
    struct DpLabel { T t; int p, pn, pl; };
    struct DpCand { double score; int k, gap; T key; };
    std::vector<std::vector<DpLabel>> dpL;
    std::vector<DpCand> dpC;
    std::vector<int> dpNode, dpSuf;
    std::vector<DpLabel> dpX, dpTmp;

    // Tron dpX (bien Pareto) vao A, giu lai bien Pareto cua hop hai danh sach.
    void dpMerge(std::vector<DpLabel>& A) {
        if (A.empty()) { A = dpX; return; }
        dpTmp.clear();
        size_t a = 0, b = 0, na = A.size(), nb = dpX.size();
        int mp = -1;
        while (a < na || b < nb) {
            const DpLabel& l = (b >= nb || (a < na && (A[a].t < dpX[b].t || (A[a].t == dpX[b].t && A[a].p >= dpX[b].p)))) ? A[a++] : dpX[b++];
            if (l.p > mp) { mp = l.p; dpTmp.push_back(l); }
        }
        A.swap(dpTmp);
    }

    std::vector<int> dpOwner;

    // steal = true: ung vien gom ca khach dang nam o tuyen khac (bi phat diem); neu duoc chon, khach do bi rut
    // khoi tuyen cu. Loi ich toan nghiem khi do co the khong tang: noi goi phai tu so sanh va hoan tac.
    bool routeDP(Sol& s, int ri, bool steal = false) {
        Route& r = s.R[ri];
        int sz = (int)r.seq.size();
        dpCalls++;
        dpC.clear();
        if (steal) {
            dpOwner.assign(I.n + 1, -1);
            for (int q = 0; q < m; q++) for (int c : s.R[q].seq) dpOwner[c] = q;
        }
        for (int k : cand) {
            if (s.vis[k] && (!steal || dpOwner[k] == ri)) continue;
            const T need = I.open[k] + I.serv[k];
            int lo = 0, hi = sz;
            while (lo < hi) {
                int mid = (lo + hi) >> 1;
                if (r.start[mid] + r.maxShift[mid] < need) lo = mid + 1; else hi = mid;
            }
            // Noi rong mot khe ve moi phia: quy hoach dong co the bo khach lan can.
            int from = std::max(0, lo - 2), bg = -1;
            T bestDet = 0;
            const T* dk = &I.dist[(size_t)k * (I.n + 1)];
            for (int g = from; g <= sz; g++) {
                if (g >= 2 && r.dep[g - 2] > I.close[k]) break;
                T det = dk[g ? r.seq[g - 1] : 0] + dk[g < sz ? r.seq[g] : 0] - r.leg[g];
                if (bg < 0 || det < bestDet) { bestDet = det; bg = g; }
            }
            if (bg < 0) continue;
            dpC.push_back({(s.vis[k] ? stealPenalty : 1.0) * (double)(std::max<T>(bestDet, 0) + I.serv[k]) / (double)I.profit[k], k, bg, I.close[k]});
        }
        if (dpC.empty()) return false;
        if ((int)dpC.size() > dpCand) {
            std::nth_element(dpC.begin(), dpC.begin() + dpCand, dpC.end(), [](const DpCand& a, const DpCand& b) { return a.score < b.score; });
            dpC.resize(dpCand);
        }
        std::sort(dpC.begin(), dpC.end(), [](const DpCand& a, const DpCand& b) { return a.gap != b.gap ? a.gap < b.gap : a.key < b.key; });
        dpNode.clear();
        size_t ci = 0;
        for (int g = 0; g <= sz; g++) {
            while (ci < dpC.size() && dpC[ci].gap == g) dpNode.push_back(dpC[ci++].k);
            if (g < sz) dpNode.push_back(r.seq[g]);
        }
        int L = (int)dpNode.size();
        if ((int)dpL.size() < L) dpL.resize(L);
        for (int i = 0; i < L; i++) dpL[i].clear();
        int cur = 0;
        for (int c : r.seq) cur += I.profit[c];
        // suf[j] = tong loi ich cua cac nut tu j tro di: can tren cho phan co the them sau nut j - 1.
        dpSuf.assign(L + 1, 0);
        for (int i = L - 1; i >= 0; i--) dpSuf[i] = dpSuf[i + 1] + I.profit[dpNode[i]];
        int bestP = -1, bn = -1, bl = -1;
        T bestEnd = 0;
        // Moi danh sach nhan luon la bien Pareto: thoi diem tang dan, loi ich tang dan.
        for (int i = 0; i < L; i++) {
            int c = dpNode[i];
            auto& Li = dpL[i];
            T st = std::max(I.open[c], I.open[0] + I.d(0, c));
            if (st <= I.close[c] && st + I.serv[c] + I.d(c, 0) <= I.tmax && I.profit[c] + dpSuf[i + 1] >= cur) {
                dpX.clear();
                dpX.push_back({st + I.serv[c], I.profit[c], -1, -1});
                dpMerge(Li);
            }
            size_t w = Li.size();
            if (!w) continue;
            const T* dc = &I.dist[(size_t)c * (I.n + 1)];
            for (size_t x = 0; x < w; x++) {
                T end = Li[x].t + dc[0];
                if (Li[x].p > bestP || (Li[x].p == bestP && end < bestEnd)) { bestP = Li[x].p; bestEnd = end; bn = i; bl = (int)x; }
            }
            for (int j = i + 1; j < L; j++) {
                int e = dpNode[j];
                const T de = dc[e], openE = I.open[e], closeE = I.close[e], servE = I.serv[e], tail = servE + I.d(e, 0);
                const int pe = I.profit[e], needP = cur - pe - dpSuf[j + 1];   // nhan co loi ich thap hon khong the dat cur
                if (Li[w - 1].p < needP) continue;
                if (std::max(openE, Li[0].t + de) > closeE) continue;
                dpX.clear();
                for (size_t x = 0; x < w; x++) {
                    if (Li[x].p < needP) continue;
                    T st2 = std::max(openE, Li[x].t + de);
                    if (st2 > closeE || st2 + tail > I.tmax) break;    // nhan sap theo thoi diem tang dan
                    T t2 = st2 + servE;
                    if (!dpX.empty() && dpX.back().t == t2) dpX.back() = {t2, Li[x].p + pe, i, (int)x};
                    else dpX.push_back({t2, Li[x].p + pe, i, (int)x});
                }
                if (!dpX.empty()) dpMerge(dpL[j]);
            }
        }
        if (bestP < cur || (bestP == cur && bestEnd >= r.endArr)) return false;
        std::vector<int> ns;
        for (int n = bn, l = bl; n >= 0;) {
            ns.push_back(dpNode[n]);
            const DpLabel& lab = dpL[n][l];
            n = lab.pn; l = lab.pl;
        }
        std::reverse(ns.begin(), ns.end());
        for (int c : r.seq) { s.vis[c] = 0; s.profit -= I.profit[c]; }
        bool touched[64] = {false};
        for (int c : ns) {
            if (s.vis[c]) {                               // khach lay tu tuyen khac
                int q = dpOwner[c];
                auto& oq = s.R[q].seq;
                oq.erase(std::find(oq.begin(), oq.end(), c));
                if (q < 64) touched[q] = true;
            } else { s.vis[c] = 1; s.profit += I.profit[c]; }
        }
        r.seq.swap(ns);
        fix(s, ri);
        if (steal) for (int q = 0; q < m && q < 64; q++) if (touched[q]) fix(s, q);
        if (bestP > cur) dpHits++;
        return true;
    }

    // Mot tuyen lay khach cua tuyen khac qua quy hoach dong, cac tuyen con lai duoc lap lai; chi nhan neu loi ich tang.
    long long stealCalls = 0, stealHits = 0;
    bool stealMove(Sol& s) {
        if (m < 2 || m > 64) return false;
        stealCalls++;
        Sol t = s;
        int ri = rng.below(m);
        if (!routeDP(t, ri, true)) return false;
        insertAll(t, 0, 2);
        for (int q = 0; q < m; q++) if (q != ri) routeDP(t, q);
        insertAll(t, 0, 2);
        if (t.profit <= s.profit) return false;
        s.R.swap(t.R); s.vis.swap(t.vis); s.profit = t.profit;
        stealHits++;
        return true;
    }

    void improve(Sol& s) {
        for (int round = 0; round < 3; round++) {
            long long before = s.profit;
            if (dpMode >= 2 && rng.below(dpEvery) == 0) for (int r = 0; r < m; r++) routeDP(s, r);
            if (stealEvery > 0 && round == 0) {
                // Tren instance ma nuoc di nay hiem khi thanh cong (duoi 3% sau 200 lan thu) thi thu thua hon 8 lan.
                int every = stealCalls >= 200 && stealHits * 33 < stealCalls ? 8 * stealEvery : stealEvery;
                if (rng.below(every) == 0) stealMove(s);
            }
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
        bool big = rng.u01() < bigRuinProb;
        double ruinFrac = big ? bigRuinFrac : this->ruinFrac;
        double segFrac = big ? std::min(1.0, 2 * this->segFrac) : this->segFrac;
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
            if (replMode == 1 || (replMode == 2 && nxt.profit + replSlack >= cur.profit)) { if (replaceMove(nxt)) insertAll(nxt, 0, 2); }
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
                    if (dpMode >= 1) {
                        bool ch = false;
                        for (int r = 0; r < m; r++) ch |= routeDP(cur, r);
                        if (ch) { insertAll(cur, 0, 2); improve(cur); }
                    }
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
    bool addRoute(const std::vector<int>& seq) {
        if (seq.empty()) return false;
        u64 key = 0;
        int p = 0;
        for (int c : seq) { key ^= zob[c]; p += I.profit[c]; }
        if (!poolKeys.insert(key).second) return false;
        PoolRoute pr{seq, p, std::vector<u64>((I.n + 64) / 64, 0)};
        for (int c : seq) pr.mask[c >> 6] |= 1ULL << (c & 63);
        pool.push_back(std::move(pr));
        return true;
    }

    void addToPool(const Sol& s) {
        if (m < 2) return;
        for (auto& r : s.R) addRoute(r.seq);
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

    // ---------- gia doi ngau tu kho tuyen ----------
    // Noi long Lagrange cua bai toan chon m tuyen roi nhau: L(lam) = sum lam + tong m gia tri rut gon lon nhat.
    bool lagPack = true;         // false: nhanh can cu, chi dung can theo loi ich tuyen (de so sanh)
    std::vector<double> lam, rc, lamBest;
    double lamUB = 0;
    long long packCalls = 0, packBetter = 0, packFull = 0;
    double packTime = 0;

    void reducedCosts(const std::vector<double>& l) {
        rc.resize(pool.size());
        for (size_t i = 0; i < pool.size(); i++) { double v = pool[i].profit; for (int c : pool[i].seq) v -= l[c]; rc[i] = v; }
    }

    void subgradient(int iters, double lb) {
        lam.resize(I.n + 1, 0.0);
        lamBest = lam; lamUB = 1e18;
        std::vector<int> cnt(I.n + 1), ord;
        double theta = 1.0;
        int since = 0;
        for (int it = 0; it < iters; it++) {
            reducedCosts(lam);
            ord.resize(pool.size());
            for (size_t i = 0; i < ord.size(); i++) ord[i] = (int)i;
            size_t k = std::min<size_t>(m, ord.size());
            std::partial_sort(ord.begin(), ord.begin() + k, ord.end(), [&](int x, int y) { return rc[x] > rc[y]; });
            double ub = 0;
            for (double v : lam) ub += v;
            std::fill(cnt.begin(), cnt.end(), 0);
            for (size_t i = 0; i < k; i++) if (rc[ord[i]] > 0) { ub += rc[ord[i]]; for (int c : pool[ord[i]].seq) cnt[c]++; }
            if (ub < lamUB - 1e-9) { lamUB = ub; lamBest = lam; since = 0; }
            else if (++since >= 10) { theta *= 0.6; since = 0; }
            double nn = 0;
            for (int c = 1; c <= I.n; c++) { int g = 1 - cnt[c]; if (g < 0 || (g > 0 && lam[c] > 0)) nn += g * g; }
            if (nn == 0 || ub <= lb + 1e-6) break;
            double step = theta * std::max(1.0, ub - lb) / nn;
            for (int c = 1; c <= I.n; c++) lam[c] = std::max(0.0, lam[c] - step * (1 - cnt[c]));
        }
        lam = lamBest;
    }

    std::vector<double> packPre;                          // tong cong don cac gia tri rut gon duong
    double packLam = 0;
    void packLagDfs(int from, int depth, long long sum, double rcSum) {
        if (sum > packBest) { packBest = sum; packSel = packCur; }
        if (depth == m) return;
        const int P = (int)pool.size(), W = (int)packUsed.size();
        for (int i = from; i < P; i++) {
            double top = packPre[std::min(P, i + m - depth)] - packPre[i];
            if (std::floor(packLam + rcSum + top + 1e-6) <= (double)packBest) return;
            if (++packNodes > 400000) return;
            bool disjoint = true;
            for (int w = 0; w < W; w++) if (packUsed[w] & pool[i].mask[w]) { disjoint = false; break; }
            if (!disjoint) continue;
            for (int w = 0; w < W; w++) packUsed[w] |= pool[i].mask[w];
            packCur.push_back(i);
            packLagDfs(i + 1, depth + 1, sum + pool[i].profit, rcSum + rc[i]);
            packCur.pop_back();
            for (int w = 0; w < W; w++) packUsed[w] &= ~pool[i].mask[w];
        }
    }

    void packLagrange() {
        double t1 = elapsed();
        packCalls++;
        long long lb = 0;
        for (auto& q : pop) lb = std::max(lb, q.s.profit);
        subgradient(150, (double)lb);
        reducedCosts(lam);
        std::vector<int> ord(pool.size());
        for (size_t i = 0; i < ord.size(); i++) ord[i] = (int)i;
        std::sort(ord.begin(), ord.end(), [&](int x, int y) { return rc[x] > rc[y]; });
        std::vector<PoolRoute> np;
        std::vector<double> nr;
        for (int i : ord) { np.push_back(std::move(pool[i])); nr.push_back(rc[i]); }
        pool.swap(np); rc.swap(nr);
        packPre.assign(pool.size() + 1, 0);
        for (size_t i = 0; i < pool.size(); i++) packPre[i + 1] = packPre[i] + std::max(0.0, rc[i]);
        packLam = 0;
        for (double v : lam) packLam += v;
        packLagDfs(0, 0, 0, 0);
        if (packBest > lb) packBetter++;
        if (packNodes > 400000) packFull++;
        packTime += elapsed() - t1;
    }

    Sol pack() {
        std::sort(pool.begin(), pool.end(), [](const PoolRoute& a, const PoolRoute& b) { return a.profit > b.profit; });
        packBest = -1; packNodes = 0;
        packCur.clear(); packSel.clear();
        packUsed.assign((I.n + 64) / 64, 0);
        if (lagPack) packLagrange(); else packDfs(0, 0, 0);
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

    std::vector<PoolRoute> poolAll;        // kho tuyen cua cac pha da ket thuc
    int phases = 0;

    void oneGeneration(long long gen) {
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
    }

    // Chay theo pha: moi pha la mot quan the moi, dung khi tri tre. Ca the tot nhat cua moi pha duoc luu lai;
    // tu moc finalFrac, cac ca the nay va kho tuyen cua moi pha duoc gop vao quan the hien tai.
    void run() {
        const double finalStart = finalFrac * timeLimit, stagMin = stagMinFrac * timeLimit;
        bool merged = false;
        long long gen = 0;
        std::vector<Sol> elites;
        while (!timeUp()) {
            phases++;
            double phaseStart = elapsed(), phaseBestTime = phaseStart;
            long long phaseBest = -1;
            pop.clear();
            for (int fails = 0; (int)pop.size() < popSize && !timeUp();) {
                Sol s = educate(construct(), eduIters / 2);
                addToPool(s);
                size_t before = pop.size();
                addToPop(s);
                if (pop.size() == before && ++fails > 4 * popSize) break;   // khong tao them duoc nghiem khac nhau
            }
            if (pop.empty()) break;
            while (!timeUp()) {
                double now = elapsed();
                if (!merged && now >= finalStart) {
                    merged = true;
                    for (auto& e : elites) addToPop(e);
                    for (auto& pr : poolAll) {
                        u64 key = 0;
                        for (int c : pr.seq) key ^= zob[c];
                        if (poolKeys.insert(key).second) pool.push_back(std::move(pr));
                    }
                    poolAll.clear();
                }
                long long pb = -1;
                for (auto& q : pop) pb = std::max(pb, q.s.profit);
                if (pb > phaseBest) { phaseBest = pb; phaseBestTime = now; }
                if (!merged && now - phaseBestTime > std::max(stagMin, stagAlpha * (phaseBestTime - phaseStart)) &&
                    finalStart - now > stagMin)
                    break;
                oneGeneration(++gen);
            }
            if (timeUp()) break;
            // Ket thuc pha: luu hai ca the tot nhat va kho tuyen.
            std::sort(pop.begin(), pop.end(), [](const Member& x, const Member& y) { return x.s.profit > y.s.profit; });
            for (size_t e = 0; e < pop.size() && e < 2; e++) elites.push_back(pop[e].s);
            if (poolReset) {
                std::sort(pool.begin(), pool.end(), [](const PoolRoute& x, const PoolRoute& y) { return x.profit > y.profit; });
                if (pool.size() > 2000) pool.resize(2000);
                for (auto& pr : pool) poolAll.push_back(std::move(pr));
                pool.clear(); poolKeys.clear();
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
    if (const char* e = getenv("TWOOPT")) M.useTwoOptStar = atoi(e);
    if (const char* e = getenv("RICHPOOL")) M.richPool = atoi(e);
    if (const char* e = getenv("TIEPROB")) M.tieProb = atof(e);
    if (const char* e = getenv("BIGP")) M.bigRuinProb = atof(e);
    if (const char* e = getenv("BIGF")) M.bigRuinFrac = atof(e);
    if (const char* e = getenv("FINALFRAC")) M.finalFrac = atof(e);
    if (const char* e = getenv("STAGALPHA")) M.stagAlpha = atof(e);
    if (const char* e = getenv("STAGMIN")) M.stagMinFrac = atof(e);
    if (const char* e = getenv("POOLRESET")) M.poolReset = atoi(e);
    if (const char* e = getenv("LAZY")) M.lazyInsert = atoi(e);
    if (const char* e = getenv("REPL")) M.replMode = atoi(e);
    if (const char* e = getenv("DPMODE")) M.dpMode = atoi(e);
    if (const char* e = getenv("DPCAND")) M.dpCand = atoi(e);
    if (const char* e = getenv("DPEVERY")) M.dpEvery = atoi(e);
    if (const char* e = getenv("STEAL")) M.stealEvery = atoi(e);
    if (const char* e = getenv("STEALPEN")) M.stealPenalty = atof(e);
    if (const char* e = getenv("LAGPACK")) M.lagPack = atoi(e);
    M.t0 = t0; M.timeLimit = timeLimit; M.outPath = out; M.popSize = popSize; M.eduIters = eduIters;
    if (!logPath.empty()) { M.log.open(logPath); M.log << "time_s,profit\n"; }
    if (!out.empty()) { std::ofstream o(out); }          // luon co file nghiem (rong van hop le)
    M.run();
    if (out.empty()) fputs(formatSolution(M.best).c_str(), stdout);
    fprintf(stderr, "profit=%lld best_time=%.3fs generations=%lld lns_iters=%lld phases=%d dp=%lld/%lld steal=%lld/%lld pack=%lld/%lld/%lld/%.2fs total=%.2fs\n",
            std::max(0LL, M.bestProfit), M.bestTime, M.generations, M.lnsIters, M.phases, M.dpHits, M.dpCalls, M.stealHits, M.stealCalls, M.packBetter, M.packFull, M.packCalls, M.packTime, M.elapsed());
    return 0;
}
