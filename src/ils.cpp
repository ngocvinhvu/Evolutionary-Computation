// ILS baseline cho TOPTW (theo Vansteenwegen et al. 2009): chen tham lam theo
// ti le profit^2 / shift voi kiem tra kha thi O(1) bang MaxShift, va buoc shake
// go mot doan khach lien tiep trong moi tuyen.
#include <chrono>
#include <random>
#include "toptw.hpp"

struct Route {
    std::vector<int> seq;
    std::vector<T> start, wait, maxShift;
    T endArr = 0;     // thoi diem ve depot
};

struct Solver {
    const Instance& I;
    int m;
    std::vector<Route> R;
    std::vector<char> visited;
    std::vector<int> cand;       // khach hang co the phuc vu duoc
    long long profit = 0;
    std::mt19937_64 rng;

    Solver(const Instance& inst, int m_, unsigned long long seed) : I(inst), m(m_), R(m_), visited(inst.n + 1, 0), rng(seed) {
        for (auto& r : R) recompute(r);
        for (int k = 1; k <= I.n; k++) {
            T st = std::max(I.open[k], I.open[0] + I.d(0, k));
            if (I.profit[k] > 0 && st <= I.close[k] && st + I.serv[k] + I.d(k, 0) <= I.tmax) cand.push_back(k);
        }
    }

    void recompute(Route& r) {
        size_t sz = r.seq.size();
        r.start.resize(sz); r.wait.resize(sz); r.maxShift.resize(sz);
        T t = I.open[0];
        int prev = 0;
        for (size_t p = 0; p < sz; p++) {
            int c = r.seq[p];
            T arr = t + I.d(prev, c);
            r.start[p] = std::max(I.open[c], arr);
            r.wait[p] = r.start[p] - arr;
            t = r.start[p] + I.serv[c];
            prev = c;
        }
        r.endArr = t + I.d(prev, 0);
        T slack = I.tmax - r.endArr;
        for (size_t p = sz; p-- > 0;) {
            r.maxShift[p] = std::min(I.close[r.seq[p]] - r.start[p], slack);
            slack = r.wait[p] + r.maxShift[p];
        }
    }

    // Chen lap lai khach co ti le tot nhat cho den khi khong chen duoc nua.
    void insertAll() {
        for (;;) {
            double bestRatio = -1;
            int bk = -1, br = -1, bp = -1;
            for (int k : cand) {
                if (visited[k]) continue;
                T bestShift = -1;
                int kr = -1, kp = -1;
                for (int ri = 0; ri < m; ri++) {
                    const Route& r = R[ri];
                    int sz = (int)r.seq.size();
                    for (int p = 0; p <= sz; p++) {
                        int prev = p ? r.seq[p - 1] : 0;
                        int next = p < sz ? r.seq[p] : 0;
                        T dep = p ? r.start[p - 1] + I.serv[prev] : I.open[0];
                        T st = std::max(I.open[k], dep + I.d(prev, k));
                        if (st > I.close[k]) continue;
                        T shift = st + I.serv[k] + I.d(k, next) - (dep + I.d(prev, next));
                        T slack = p < sz ? r.wait[p] + r.maxShift[p] : I.tmax - r.endArr;
                        if (shift > slack) continue;
                        if (kr < 0 || shift < bestShift) { bestShift = shift; kr = ri; kp = p; }
                    }
                }
                if (kr < 0) continue;
                double ratio = (double)I.profit[k] * I.profit[k] / (double)std::max<T>(bestShift, 1);
                if (ratio > bestRatio) { bestRatio = ratio; bk = k; br = kr; bp = kp; }
            }
            if (bk < 0) return;
            R[br].seq.insert(R[br].seq.begin() + bp, bk);
            recompute(R[br]);
            visited[bk] = 1;
            profit += I.profit[bk];
        }
    }

    // Go s khach lien tiep (vong lai dau tuyen) o moi tuyen, bat dau tai vi tri ngau nhien.
    void shake(int s) {
        for (auto& r : R) {
            int sz = (int)r.seq.size();
            if (!sz) continue;
            int cnt = std::min(s, sz), from = (int)(rng() % sz);
            std::vector<int> keep;
            for (int p = 0; p < sz; p++) {
                int off = (p - from + sz) % sz;
                if (off < cnt) { visited[r.seq[p]] = 0; profit -= I.profit[r.seq[p]]; }
                else keep.push_back(r.seq[p]);
            }
            r.seq.swap(keep);
            recompute(r);
        }
    }

    std::vector<std::vector<int>> routes() const {
        std::vector<std::vector<int>> out;
        for (auto& r : R) out.push_back(r.seq);
        return out;
    }
};

static bool writeFile(const std::string& path, const std::string& text) {
    std::string tmp = path + ".tmp";
    { std::ofstream o(tmp); if (!o) return false; o << text; if (!o.flush()) return false; }
    return rename(tmp.c_str(), path.c_str()) == 0;
}

int main(int argc, char** argv) {
    std::string inst, out, logPath, dec = "auto";
    int m = -1, noImpLimit = 150;
    unsigned long long seed = 42;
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
        else if (a == "--no-improve" && has) noImpLimit = atoi(argv[++i]);
        else if (inst.empty() && a[0] != '-') inst = a;
        else { fprintf(stderr, "Tham so khong hop le: %s\n", a.c_str()); return 2; }
    }
    if (inst.empty() || m < 1) {
        fprintf(stderr, "Dung: ils <instance> -m <so xe> [--seed S] [--time giay] [--out file]\n"
                        "           [--log file.csv] [--decimals auto|exact|K] [--no-improve N]\n");
        return 2;
    }
    auto t0 = std::chrono::steady_clock::now();
    auto elapsed = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };

    int d = dec == "auto" ? autoDecimals(inst) : dec == "exact" ? -1 : atoi(dec.c_str());
    Instance I;
    std::string err;
    if (!loadInstance(inst, d, I, err)) { fprintf(stderr, "Loi: %s\n", err.c_str()); return 2; }
    fprintf(stderr, "n=%d m=%d Tmax=%.3f decimals=%s seed=%llu time=%.1fs\n", I.n, m, (double)I.tmax / SCALE,
            d < 0 ? "exact" : std::to_string(d).c_str(), seed, timeLimit);

    std::ofstream log;
    if (!logPath.empty()) { log.open(logPath); log << "time_s,profit\n"; }

    Solver S(I, m, seed);
    std::vector<std::vector<int>> best(m);
    long long bestProfit = -1;
    double bestTime = 0;
    long long iters = 0;
    int noImp = 0, s = 1;
    int sMax = std::max(1, I.n / (3 * m));

    // Luu nghiem tot nhat ngay khi tim thay, sau khi checker noi bo xac nhan hop le.
    auto record = [&]() -> bool {
        auto r = S.routes();
        long long p;
        if (!verify(I, r, m, p, err) || p != S.profit) {
            fprintf(stderr, "LOI NOI BO: nghiem khong hop le (%s), bo qua\n", err.c_str());
            return false;
        }
        best = r; bestProfit = p; bestTime = elapsed();
        if (log.is_open()) log << bestTime << ',' << p << std::endl;
        if (!out.empty() && !writeFile(out, formatSolution(best)))
            fprintf(stderr, "Canh bao: khong ghi duoc %s\n", out.c_str());
        return true;
    };

    for (;;) {
        S.insertAll();
        iters++;
        // Neu checker noi bo tu choi (khong nen xay ra) thi quay ve nghiem tot nhat thay vi dung chuong trinh.
        bool improved = false, bad = false;
        if (S.profit > bestProfit) { improved = record(); bad = !improved; }
        if (improved) {
            noImp = 0; s = 1;
        } else if (bad || ++noImp >= noImpLimit) {
            // Tri tre: quay ve nghiem tot nhat.
            for (int ri = 0; ri < m; ri++) { S.R[ri].seq = best[ri]; S.recompute(S.R[ri]); }
            std::fill(S.visited.begin(), S.visited.end(), 0);
            for (auto& r : best) for (int c : r) S.visited[c] = 1;
            S.profit = std::max(0LL, bestProfit);
            noImp = 0; s = 1;
        }
        if (elapsed() >= timeLimit) break;
        S.shake(s);
        if (++s > sMax) s = 1;
    }

    if (out.empty()) fputs(formatSolution(best).c_str(), stdout);
    fprintf(stderr, "profit=%lld best_time=%.3fs iters=%lld total=%.2fs\n", bestProfit, bestTime, iters, elapsed());
    return 0;
}
