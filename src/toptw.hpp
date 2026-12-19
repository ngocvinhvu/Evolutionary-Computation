// TOPTW: instance parser + solution checker (dung chung cho solver va checker).
// Moi dai luong thoi gian duoc luu bang so nguyen 64-bit, don vi 1e-6,
// de viec kiem tra cua so thoi gian khong phu thuoc sai so dau phay dong.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

typedef long long T;
static const T SCALE = 1000000;

struct Instance {
    int n = 0;                       // so khach hang (dinh 1..n), dinh 0 la depot
    std::vector<double> x, y;
    std::vector<T> serv, open, close;
    std::vector<int> profit;
    std::vector<T> dist;             // (n+1) x (n+1)
    T tmax = 0;                      // han quay ve depot = close[0]
    int decimals = 1;                // so chu so thap phan giu lai khi cat khoang cach; -1 = khong cat
    T d(int i, int j) const { return dist[(size_t)i * (n + 1) + j]; }
};

static inline T toT(double v) { return (T)llround(v * (double)SCALE); }

// Quy uoc KU Leuven: Solomon (c*, r*, rc*) cat 1 chu so, Cordeau (pr*) cat 2 chu so.
static inline int autoDecimals(const std::string& path) {
    size_t p = path.find_last_of("/\\");
    std::string base = (p == std::string::npos) ? path : path.substr(p + 1);
    return (!base.empty() && (base[0] == 'p' || base[0] == 'P')) ? 2 : 1;
}

// Dinh dang KU Leuven: dong 1 "k v N t", dong 2 "D Q", sau do moi dinh mot dong
// "i x y d S f a list O C". O va C luon la hai so cuoi dong.
static inline bool loadInstance(const std::string& path, int decimals, Instance& I, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "khong mo duoc file " + path; return false; }
    std::string line;
    while (std::getline(f, line)) {
        std::istringstream ss(line);
        std::vector<double> tok;
        double v;
        while (ss >> v) tok.push_back(v);
        if (tok.size() < 7) continue;            // dong tieu de hoac dong trong
        int id = (int)llround(tok[0]);
        if (id != (int)I.x.size()) {
            err = "chi so dinh khong lien tuc tai dong: " + line;
            return false;
        }
        I.x.push_back(tok[1]);
        I.y.push_back(tok[2]);
        I.serv.push_back(toT(tok[3]));
        I.profit.push_back((int)llround(tok[4]));
        I.open.push_back(toT(tok[tok.size() - 2]));
        I.close.push_back(toT(tok[tok.size() - 1]));
    }
    if (I.x.size() < 2) { err = "file khong co khach hang nao"; return false; }
    I.n = (int)I.x.size() - 1;
    I.tmax = I.close[0];
    I.decimals = decimals;
    int N = I.n + 1;
    I.dist.assign((size_t)N * N, 0);
    T unit = 1;
    double pw = 1;
    if (decimals >= 0) {
        if (decimals > 6) { err = "decimals phai <= 6"; return false; }
        for (int k = 0; k < decimals; k++) pw *= 10;
        unit = SCALE / (T)llround(pw);
    }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            if (i == j) continue;
            double e = std::hypot(I.x[i] - I.x[j], I.y[i] - I.y[j]);
            I.dist[(size_t)i * N + j] =
                decimals >= 0 ? (T)std::floor(e * pw + 1e-9) * unit : toT(e);
        }
    return true;
}

// Kiem tra nghiem. routes: moi tuyen la day khach hang, khong ghi depot.
static inline bool verify(const Instance& I, const std::vector<std::vector<int>>& routes, int m,
                          long long& profit, std::string& err) {
    profit = 0;
    int used = 0;
    for (auto& r : routes) if (!r.empty()) used++;
    if (used > m) { err = "so tuyen " + std::to_string(used) + " vuot m = " + std::to_string(m); return false; }
    std::vector<char> seen(I.n + 1, 0);
    for (size_t ri = 0; ri < routes.size(); ri++) {
        T t = I.open[0];
        int prev = 0;
        for (int c : routes[ri]) {
            std::string where = "tuyen " + std::to_string(ri + 1) + ", khach " + std::to_string(c);
            if (c < 1 || c > I.n) { err = where + ": chi so khong hop le"; return false; }
            if (seen[c]) { err = where + ": bi phuc vu hai lan"; return false; }
            seen[c] = 1;
            t = std::max(I.open[c], t + I.d(prev, c));
            if (t > I.close[c]) { err = where + ": bat dau phuc vu sau khi cua so dong"; return false; }
            t += I.serv[c];
            profit += I.profit[c];
            prev = c;
        }
        if (t + I.d(prev, 0) > I.tmax) {
            err = "tuyen " + std::to_string(ri + 1) + ": ve depot tre han";
            return false;
        }
    }
    return true;
}

static inline std::string formatSolution(const std::vector<std::vector<int>>& routes) {
    std::ostringstream o;
    int k = 0;
    for (auto& r : routes) {
        if (r.empty()) continue;
        o << "Route " << ++k << ":";
        for (int c : r) o << ' ' << c;
        o << '\n';
    }
    return o.str();
}

// Doc file nghiem dang "Route 1: 3 8 12 6".
static inline bool loadSolution(const std::string& path, std::vector<std::vector<int>>& routes, std::string& err) {
    std::ifstream f(path);
    if (!f) { err = "khong mo duoc file " + path; return false; }
    std::string line;
    while (std::getline(f, line)) {
        size_t c = line.find(':');
        if (c == std::string::npos) {
            if (line.find_first_not_of(" \t\r") != std::string::npos) { err = "dong sai dinh dang: " + line; return false; }
            continue;
        }
        std::istringstream ss(line.substr(c + 1));
        std::vector<int> r;
        std::string w;
        while (ss >> w) {
            try {
                size_t pos;
                int v = std::stoi(w, &pos);
                if (pos != w.size()) throw 0;
                r.push_back(v);
            } catch (...) { err = "gia tri khong phai so nguyen: " + w; return false; }
        }
        routes.push_back(r);
    }
    return true;
}
