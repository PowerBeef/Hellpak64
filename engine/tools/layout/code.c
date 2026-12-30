// SPDX-License-Identifier: GPL-2.0-or-later
// Place functions in the 16 KiB instruction cache.
//
// Finds cache positions by simulated annealing. A direct-mapped cache has 512
// independent sets, so moving one function only changes the sets that it leaves
// and enters. Their misses are counted exactly, from the recorded accesses.
//
// code TRACE FUNCTIONS.txt SECONDS SEED OUT.txt [START.txt]
// EVERY=n uses one picture in n, LAM=x charges for padding, PAGES=n
// allows n caches full of hot code, MINW=n sets the lowest number of accesses.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef uint32_t u32;
typedef struct {
    u32 a, s;
    char n[80], o[80];
    int lines, off, hot;
    double w;
    int first;
} unit;
static unit U[4000];
static int nu;
typedef struct {
    u32 *t;
    int n, cap;
    int u, i;
} line;
static line L[0x40000];
static int *bySet[512], nSet[512], cSet[512];
static long cost[512];
static uint64_t rs = 88172645463325252ull;
static double rnd(void) {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return (rs >> 11) / 9007199254740992.0;
}
static long eval(int s) {
    int k = 0;
    static const u32 *h[256], *e[256];
    for (int j = 0; j < nSet[s] && k < 256; j++) {
        line *l = &L[bySet[s][j]];
        if (l->n) {
            h[k] = l->t;
            e[k++] = l->t + l->n;
        }
    }
    long c = 0;
    if (k == 1) return 1;
    while (k > 1) {
        int m = 0;
        u32 a = ~0u, b = ~0u;
        for (int j = 0; j < k; j++) {
            u32 v = *h[j];
            if (v < a) {
                b = a;
                a = v;
                m = j;
            } else if (v < b)
                b = v;
        }
        c++;
        const u32 *p = h[m];
        while (p < e[m] && *p < b) p++;
        h[m] = p;
        if (p == e[m]) {
            k--;
            h[m] = h[k];
            e[m] = e[k];
        }
    }
    return c + k;
}
static void add(int s, int l) {
    if (nSet[s] == cSet[s]) bySet[s] = realloc(bySet[s], 4 * (cSet[s] = cSet[s] * 2 + 8));
    bySet[s][nSet[s]++] = l;
}
static void del(int s, int l) {
    for (int j = 0; j < nSet[s]; j++)
        if (bySet[s][j] == l) {
            bySet[s][j] = bySet[s][--nSet[s]];
            return;
        }
    abort();
}
static int dep[512], P = 9;
static double lam;
static long pen;
static void shift(int u, int off, int d) {
    for (int i = 0; i < U[u].lines; i++) {
        int s = (off + i) & 511;
        pen -= dep[s] > P ? dep[s] - P : 0;
        dep[s] += d;
        pen += dep[s] > P ? dep[s] - P : 0;
    }
}
static void place(int u, int off) {
    if (U[u].hot) {
        shift(u, U[u].off, -1);
        shift(u, off, 1);
    }
    for (int i = 0; i < U[u].lines; i++)
        if (L[U[u].first + i].n) {
            del((U[u].off + i) & 511, U[u].first + i);
            add((off + i) & 511, U[u].first + i);
        }
    U[u].off = off;
}
int main(int c, char **v) { // iopt trace units seconds seed out [start]
    FILE *f = fopen(v[2], "r");
    while (fscanf(f, "%u %u %79s %79s", &U[nu].a, &U[nu].s, U[nu].n, U[nu].o) == 4) nu++;
    fclose(f);
    for (int i = 1; i < nu; i++)
        for (int j = i; j && U[j].a < U[j - 1].a; j--) {
            unit t = U[j];
            U[j] = U[j - 1];
            U[j - 1] = t;
        }
    f = fopen(v[1], "rb");
    fseek(f, 0, 2);
    long n = ftell(f) / 4;
    rewind(f);
    u32 *e = malloc(n * 4);
    if (fread(e, 4, n, f) != (size_t)n) return 1;
    fclose(f);
    int step = atoi(getenv("EVERY") ? getenv("EVERY") : "1"), pic = 0, use = 0, pics = 0;
    u32 tm = 0;
    static int start[0x40000];
    memset(start, -1, sizeof start);
    for (int i = 0; i < nu; i++)
        for (u32 a = U[i].a >> 5; a <= (U[i].a + U[i].s - 1) >> 5; a++)
            if (start[a] < 0)
                start[a] = i;
            else if ((U[i].a >> 5) == a && (U[i].a & 31) < 16)
                start[a] = i;
    for (long i = 0; i < n; i++) {
        int t = e[i] & 7;
        if (t == 7) {
            use = pic++ % step == 0;
            pics += use;
            continue;
        }
        if (t || !use) continue;
        line *l = &L[e[i] >> 8];
        if (l->n == l->cap) l->t = realloc(l->t, 4 * (l->cap = l->cap * 2 + 4));
        l->t[l->n++] = tm++;
    }
    free(e);
    // units: lines contiguous in L by address; a line shared by two units goes to the later one
    long tot = 0;
    for (int a = 0; a < 0x40000; a++)
        if (L[a].n) {
            int u = start[a];
            L[a].u = u;
            add(a & 511, a);
            if (u >= 0) U[u].w += L[a].n;
        }
    for (int i = 0; i < nu; i++) {
        int f0 = U[i].a >> 5, l0 = (U[i].a + U[i].s - 1) >> 5;
        while (f0 <= l0 && start[f0] != i) f0++;
        U[i].first = f0;
        U[i].lines = l0 - f0 + 1;
        while (U[i].lines > 0 && start[f0 + U[i].lines - 1] != i) U[i].lines--;
        U[i].off = f0 & 511;
    }
    for (int s = 0; s < 512; s++) tot += cost[s] = eval(s);
    double ms = 48.0 / 93750 / pics;
    printf("pics %d events %u base %.3f ms\n", pics, tm, tot * ms);
    int *H = malloc(4 * nu), nh = 0;
    long sz = 0;
    double lim = atof(getenv("MINW") ? getenv("MINW") : "20");
    for (int i = 0; i < nu; i++)
        if (U[i].w / pics >= lim && U[i].lines > 0 && U[i].lines < 512) {
            H[nh++] = i;
            U[i].hot = 1;
            sz += U[i].lines;
            shift(i, U[i].off, 1);
        }
    if (getenv("PAGES")) P = atoi(getenv("PAGES"));
    pen = 0;
    for (int s = 0; s < 512; s++) pen += dep[s] > P ? dep[s] - P : 0;
    lam = (getenv("LAM") ? atof(getenv("LAM")) : 0) * pics;
    printf("hot units %d, %ld bytes\n", nh, sz * 32);
    rs ^= atol(v[4]) * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 10; i++) rnd();
    if (c > 6) {
        f = fopen(v[6], "r");
        char a[80], b[80];
        int o;
        while (fscanf(f, "%d %79s %79s", &o, a, b) == 3)
            for (int i = 0; i < nu; i++)
                if (!strcmp(a, U[i].n) && !strcmp(b, U[i].o) && U[i].lines > 0) place(i, o);
        fclose(f);
        tot = 0;
        for (int s = 0; s < 512; s++) tot += cost[s] = eval(s);
        printf("start %.3f\n", tot * ms);
        if (atof(v[3]) <= 0) return 0;
    }
    double t0 = time(0), T = atof(v[3]);
    double best = 1e30;
    long it = 0;
    int *bo = malloc(4 * nu);
    for (int i = 0; i < nu; i++) bo[i] = U[i].off;
    double T0 = tot * 2e-3, T1 = tot * 2e-6, temp = T0;
    for (;; it++) {
        if (it % 64 == 0) {
            double x = (time(0) - t0) / T;
            if (x >= 1) break;
            temp = T0 * pow(T1 / T0, x);
        }
        int u = H[(int)(rnd() * nh)], w = -1, o = U[u].off, ow = 0, q;
        double r = rnd();
        if (r < .35)
            q = (int)(rnd() * 512);
        else if (r < .55)
            q = (o + (int)(rnd() * 17) - 8) & 511;
        else if (r < .8) {
            int z = H[(int)(rnd() * nh)];
            q = rnd() < .5 ? (U[z].off + U[z].lines) & 511 : (U[z].off - U[u].lines) & 511;
        } else {
            w = H[(int)(rnd() * nh)];
            if (w == u) continue;
            ow = U[w].off;
            q = ow;
        }
        static char m[512];
        static int A[512];
        int na = 0;
#define MK(uu, oo)                                                                                           \
    for (int i = 0; i < U[uu].lines; i++) {                                                                  \
        int s = ((oo) + i) & 511;                                                                            \
        if (!m[s]) {                                                                                         \
            m[s] = 1;                                                                                        \
            A[na++] = s;                                                                                     \
        }                                                                                                    \
    }
        MK(u, o) MK(u, q) if (w >= 0) { MK(w, ow) MK(w, o) }
        long p0 = pen;
        place(u, q);
        if (w >= 0) place(w, o);
        long d = 0;
        static long nc[512];
        for (int i = 0; i < na; i++) {
            int s = A[i];
            nc[s] = eval(s);
            d += nc[s] - cost[s];
        }
        double dd = d + lam * (pen - p0);
        if (dd <= 0 || rnd() < exp(-dd / temp)) {
            tot += d;
            for (int i = 0; i < na; i++) cost[A[i]] = nc[A[i]];
            if (tot + lam * pen < best) {
                best = tot + lam * pen;
                for (int i = 0; i < nu; i++) bo[i] = U[i].off;
            }
        } else {
            place(u, o);
            if (w >= 0) place(w, ow);
        }
        for (int i = 0; i < na; i++) m[A[i]] = 0;
    }
    printf("iterations %ld best %.3f ms, over %ld\n", it, best * ms, pen);
    f = fopen(v[5], "w");
    for (int i = 0; i < nh; i++) {
        int u = H[i];
        fprintf(f, "%d %s %s\n", bo[u], U[u].n, U[u].o);
    }
    fclose(f);
}
