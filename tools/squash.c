/* squash <in> <out>: AV's LZ, as tools/disc.py unpacks it (4096-byte ring from 0xFEE, 3 to 18 bytes a match), best path */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int c, char **v) {
    FILE *f = fopen(v[1], "rb"); long n, i, j; fseek(f, 0, 2); n = ftell(f); rewind(f);
    unsigned char *d = malloc(n), *o = malloc(n + n / 8 + 64); if (fread(d, 1, n, f) != (size_t)n) return 1; fclose(f);
    int *head = malloc(65536 * 256 * sizeof(int)), *prev = malloc(n * sizeof(int)), *ml = calloc(n, 4), *mo = calloc(n, 4), *cost = calloc(n + 1, 4), *pick = calloc(n, 4);
    memset(head, 255, 65536 * 256 * sizeof(int));
    for (i = 0; i + 2 < n; i++) {
        int h = d[i] << 16 | d[i + 1] << 8 | d[i + 2];
        for (j = head[h]; j >= 0 && i - j <= 4078; j = prev[j]) { int l = 3; while (l < 18 && i + l < n && d[i + l] == d[j + l]) l++; if (l > ml[i]) { ml[i] = l; mo[i] = j; if (l == 18) break; } }
        prev[i] = head[h]; head[h] = i;
    }
    for (i = n - 1; i >= 0; i--) { int b = cost[i + 1] + 9, l, k = 1; for (l = 3; l <= ml[i]; l++) if (cost[i + l] + 17 < b) { b = cost[i + l] + 17; k = l; } cost[i] = b; pick[i] = k; }
    long p = 8, fl = 0; int bit = 8;
    for (i = 0; i < n;) {
        if (bit == 8) { fl = p++; o[fl] = 0; bit = 0; }
        if (pick[i] == 1) { o[fl] |= 1 << bit; o[p++] = d[i++]; }
        else { int q = (mo[i] + 0xFEE) & 4095; o[p++] = q; o[p++] = (q >> 4 & 0xF0) | (pick[i] - 3); i += pick[i]; }
        bit++;
    }
    for (i = 0; i < 4; i++) { o[i] = (p - 8) >> 8 * i; o[4 + i] = n >> 8 * i; }
    f = fopen(v[2], "wb"); fwrite(o, 1, p, f); fclose(f); return 0;
}
