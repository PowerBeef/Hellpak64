// SPDX-License-Identifier: GPL-2.0-or-later
// Place variables in the 8 KiB data cache, counting fills and writebacks.
//
// Finds cache positions by simulated annealing. A direct-mapped cache has 512
// independent sets, so moving one variable only changes the sets that it leaves
// and enters. Their misses are counted exactly, from the recorded accesses.
//
// data TRACE VARIABLES SECONDS SEED OUT.txt [START.txt]
// EVERY=n uses one picture in n, LAM=x charges for padding, NOSTACK=1
// leaves the stack where it is.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
typedef uint32_t u32;
typedef struct {
    u32 t, k;
} ev; // k = line<<3|type
typedef struct {
    ev *e;
    int n, c;
} list;
typedef struct {
    char g[8], n[120];
    int size, lines, off, first, mov, al;
    double w;
} unit;
static unit U[2000];
static list FX[512];
static list *LN;
static int nl;
static int *bySet[512], nSet[512], cSet[512];
static double cost[512];
static uint64_t rs = 88172645463325252ull;
static double rnd(void) {
    rs ^= rs << 13;
    rs ^= rs >> 7;
    rs ^= rs << 17;
    return (rs >> 11) / 9007199254740992.0;
}
static void push(list *l, u32 t, u32 k) {
    if (l->n == l->c) l->e = realloc(l->e, 8 * (l->c = l->c * 2 + 4));
    l->e[l->n++] = (ev){t, k};
}
static long eval(int s) {
    static ev *h[600], *en[600];
    int k = 0;
    if (FX[s].n) {
        h[0] = FX[s].e;
        en[0] = h[0] + FX[s].n;
        k = 1;
    }
    for (int j = 0; j < nSet[s]; j++) {
        list *l = LN + bySet[s][j];
        if (l->n) {
            h[k] = l->e;
            en[k++] = l->e + l->n;
        }
    }
    u32 tag = ~0u;
    int d = 0;
    long c = 0;
    while (k) {
        int m = 0;
        u32 a = ~0u, b = ~0u;
        for (int j = 0; j < k; j++) {
            u32 v = h[j]->t;
            if (v < a) {
                b = a;
                a = v;
                m = j;
            } else if (v < b)
                b = v;
        }
        ev *p = h[m], *e = en[m];
        for (; p < e && p->t < b; p++) {
            u32 l = p->k >> 3;
            switch (p->k & 7) {
            case 1:
                if (tag != l) {
                    c += 1 + d;
                    d = 0;
                    tag = l;
                }
                break;
            case 2:
                if (tag != l) {
                    c += 1 + d;
                    tag = l;
                }
                d = 1;
                break;
            case 3:
                if (tag != l) {
                    c += d;
                    tag = l;
                }
                d = 1;
                break;
            case 4:
                if (tag == l && d) {
                    c++;
                    d = 0;
                }
                break;
            case 5:
                c += d;
                d = 0;
                tag = ~0u;
                break;
            case 6:
                if (tag == l) {
                    c += d;
                    d = 0;
                    tag = ~0u;
                }
                break;
            }
        }
        h[m] = p;
        if (p == e) {
            k--;
            h[m] = h[k];
            en[m] = en[k];
        }
    }
    return c;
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
static int dep[8][512], PG[8], gi[2000] = {[0 ... 1999] = -1};
static long pen;
static double lam;
static void shift(int u, int o, int d) {
    int g = gi[u];
    if (g < 0 || !lam && 0) return;
    for (int i = 0; i < U[u].lines; i++) {
        int *q = &dep[g][(o + i) & 511];
        pen -= *q > PG[g] ? *q - PG[g] : 0;
        *q += d;
        pen += *q > PG[g] ? *q - PG[g] : 0;
    }
}
static void place(int u, int o) {
    shift(u, U[u].off, -1);
    shift(u, o, 1);
    for (int i = 0; i < U[u].lines; i++) {
        int l = U[u].first + i;
        if (LN[l].n) {
            del((U[u].off + i) & 511, l);
            add((o + i) & 511, l);
        }
    }
    U[u].off = o;
}
int main(int c, char **v) { // dopt trace units seconds seed out [start]
    FILE *f = fopen(v[2], "r");
    int nu, np;
    if (fscanf(f, "%d %d", &nu, &np) != 2) return 1;
    for (int i = 0; i < nu; i++)
        if (fscanf(f, "%7s %d %d %119s", U[i].g, &U[i].size, &U[i].al, U[i].n) != 4) return 1;
    int *pu = malloc(4 * 0x800000 / 2);
    memset(pu, -1, 4 * 0x400000);
    int *po = malloc(4 * 0x400000);
    for (int i = 0; i < np; i++) {
        int a, s, u, o;
        if (fscanf(f, "%d %d %d %d", &a, &s, &u, &o) != 4) return 1;
        for (int b = a & ~1; b < a + s; b += 2) {
            pu[b >> 1] = u;
            po[b >> 1] = o + b - a;
        }
        if (!o) U[u].off = a >> 4 & 511;
    }
    fclose(f);
    for (int i = 0; i < nu; i++) {
        U[i].first = nl;
        U[i].lines = (U[i].size + 15) / 16;
        nl += U[i].lines;
        U[i].mov = 1;
    }
    LN = calloc(nl, sizeof *LN);
    f = fopen(v[1], "rb");
    fseek(f, 0, 2);
    long n = ftell(f) / 4;
    rewind(f);
    u32 *e = malloc(n * 4);
    if (fread(e, 4, n, f) != (size_t)n) return 1;
    fclose(f);
    int step = getenv("EVERY") ? atoi(getenv("EVERY")) : 1, pic = 0, use = 0, pics = 0;
    u32 t = 0, last = ~0u;
    int lt = 0;
    for (long i = 0; i < n; i++) {
        int y = e[i] & 7;
        u32 a = e[i] >> 3;
        if (y == 7) {
            use = pic++ % step == 0;
            pics += use;
            continue;
        }
        if (!y || !use) continue;
        if (y == 5) {
            push(FX + (a >> 4 & 511), t++, 5);
            last = ~0u;
            continue;
        }
        int u = pu[a >> 1];
        u32 l;
        if (u >= 0)
            l = U[u].first + (po[a >> 1] >> 4);
        else
            l = 0x1000000 + (a >> 4);
        if (l == last && y <= 3 && (y == 1 || lt >= 2)) continue;
        last = l;
        lt = y;
        if (u >= 0) {
            push(LN + l, t++, l << 3 | y);
            U[u].w++;
        } else
            push(FX + (a >> 4 & 511), t++, l << 3 | y);
    }
    free(e);
    for (int i = 0; i < nu; i++)
        for (int j = 0; j < U[i].lines; j++)
            if (LN[U[i].first + j].n) add((U[i].off + j) & 511, U[i].first + j);
    double tot = 0;
    for (int s = 0; s < 512; s++) tot += cost[s] = eval(s);
    double ms = 40.0 / 93750 / pics;
    printf("pics %d events %u base %.3f ms\n", pics, t, tot * ms);
    rs ^= atol(v[4]) * 0x9E3779B97F4A7C15ull;
    for (int i = 0; i < 10; i++) rnd();
    if (c > 6) {
        f = fopen(v[6], "r");
        int o;
        char g[9], b[200];
        while (fscanf(f, "%d %8s %199s", &o, g, b) == 3)
            for (int i = 0; i < nu; i++)
                if (!strcmp(b, U[i].n)) place(i, o - o % U[i].al);
        fclose(f);
        tot = 0;
        for (int s = 0; s < 512; s++) tot += cost[s] = eval(s);
        printf("start %.3f\n", tot * ms);
        if (atof(v[3]) <= 0) return 0;
    }
    const char *GN[] = {"bss", "dbss", "data", "ddata", "rodata"};
    long gs[8] = {0};
    for (int i = 0; i < nu; i++) {
        gi[i] = -1;
        for (int g = 0; g < 5; g++)
            if (!strcmp(U[i].g, GN[g]) && U[i].w / pics >= 8) {
                gi[i] = g;
                gs[g] += U[i].lines;
            }
    }
    for (int g = 0; g < 5; g++) PG[g] = 1 << 20;
    for (int i = 0; i < nu; i++) shift(i, U[i].off, 1);
    pen = 0;
    for (int g = 0; g < 5; g++) {
        PG[g] = (gs[g] + 511) / 512 + (gs[g] % 512 > 420);
        for (int s = 0; s < 512; s++) pen += dep[g][s] > PG[g] ? dep[g][s] - PG[g] : 0;
        printf("%s pages %d of %.2f\n", GN[g], PG[g], gs[g] / 512.);
    }
    lam = (getenv("LAM") ? atof(getenv("LAM")) : 0) * pics;
    printf("over %ld\n", pen);
    int *H = malloc(4 * nu), nh = 0;
    for (int i = 0; i < nu; i++)
        if (U[i].w / pics >= 8 && !(getenv("NOSTACK") && !strcmp(U[i].g, "stack"))) H[nh++] = i;
    printf("movable %d\n", nh);
    double t0 = time(0), T = atof(v[3]), best = 1e30, T0 = tot * 2e-3, T1 = tot * 2e-6, temp = T0;
    long it = 0;
    int *bo = malloc(4 * nu);
    for (;; it++) {
        if (it % 16 == 0) {
            double x = (time(0) - t0) / T;
            if (x >= 1) break;
            temp = T0 * pow(T1 / T0, x);
        }
        int u = H[(int)(rnd() * nh)], w = -1, o = U[u].off, ow = 0, q;
        double r = rnd();
        if (U[u].lines > 512 && rnd() < .6) continue;
        if (r < .4)
            q = (int)(rnd() * 512);
        else if (r < .65)
            q = (o + (int)(rnd() * 17) - 8) & 511;
        else if (r < .8) {
            int z = H[(int)(rnd() * nh)];
            q = rnd() < .5 ? (U[z].off + U[z].lines) & 511 : (U[z].off - U[u].lines) & 511;
        } else {
            w = H[(int)(rnd() * nh)];
            if (w == u || U[w].lines > 512) continue;
            ow = U[w].off;
            q = ow;
        }
        if (q % U[u].al) q -= q % U[u].al;
        if (q == o && w < 0) continue;
        if (w >= 0 && (ow % U[u].al || o % U[w].al)) continue;
        static char m[512];
        static int A[512];
        int na = 0;
#define MK(uu, oo)                                                                                           \
    for (int i = 0; i < U[uu].lines; i++)                                                                    \
        if (LN[U[uu].first + i].n) {                                                                         \
            int s = ((oo) + i) & 511;                                                                        \
            if (!m[s]) {                                                                                     \
                m[s] = 1;                                                                                    \
                A[na++] = s;                                                                                 \
            }                                                                                                \
        }
        MK(u, o) MK(u, q) if (w >= 0) { MK(w, ow) MK(w, o) }
        long p0 = pen;
        place(u, q);
        if (w >= 0) place(w, o);
        double d = 0;
        static double nc[512];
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
    for (int i = 0; i < nh; i++) fprintf(f, "%d %s %s\n", bo[H[i]], U[H[i]].g, U[H[i]].n);
    fclose(f);
}
