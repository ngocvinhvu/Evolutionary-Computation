// Dung: checker <instance> <solution> -m <so xe> [--decimals auto|exact|K]
#include "toptw.hpp"

int main(int argc, char** argv) {
    std::string inst, sol, dec = "auto";
    int m = -1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "-m" && i + 1 < argc) m = atoi(argv[++i]);
        else if (a == "--decimals" && i + 1 < argc) dec = argv[++i];
        else if (inst.empty()) inst = a;
        else if (sol.empty()) sol = a;
    }
    if (inst.empty() || sol.empty() || m < 1) {
        fprintf(stderr, "Dung: checker <instance> <solution> -m <so xe> [--decimals auto|exact|K]\n");
        return 2;
    }
    int d = dec == "auto" ? autoDecimals(inst) : dec == "exact" ? -1 : atoi(dec.c_str());
    Instance I;
    std::string err;
    if (!loadInstance(inst, d, I, err)) { fprintf(stderr, "Loi: %s\n", err.c_str()); return 2; }
    std::vector<std::vector<int>> routes;
    if (!loadSolution(sol, routes, err)) { printf("INVALID: %s\n", err.c_str()); return 1; }
    long long p;
    if (!verify(I, routes, m, p, err)) { printf("INVALID: %s\n", err.c_str()); return 1; }
    printf("VALID profit=%lld routes=%zu\n", p, routes.size());
    return 0;
}
