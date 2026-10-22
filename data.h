/*
 *	DATA.H
 *	------
 *	Random numbers and the array being searched
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_DATA_H
#define SEARCHCLI_DATA_H

#include <math.h>

/*---- RANDOM NUMBERS (xorshift64, reproducible with /seed) ----*/
static unsigned long long g_rng = 88172645463325252ULL;

static void rng_seed(unsigned long long s) { g_rng = s ? s * 2654435761ULL + 1 : 88172645463325252ULL; }

static unsigned rng_next(void) {
	g_rng ^= g_rng << 13;
	g_rng ^= g_rng >> 7;
	g_rng ^= g_rng << 17;
	return (unsigned)(g_rng >> 32);
}

static int rng_int(int n) { return n <= 1 ? 0 : (int)(rng_next() % (unsigned)n); }	/* 0..n-1 */

/*---- ARRAYS ------------------------------*/
#define MAX_N		64
#define VALUE_MAX	99		/* generated values stay two digits wide */

enum { D_SORTED, D_UNIFORM, D_SKEWED, D_DUPS, D_RANDOM, D_CUSTOM, D_KINDS };
static const char * DATA_NAMES[D_KINDS] = { "sorted", "uniform", "skewed", "dups", "random", "custom" };
static const char * DATA_DESC[D_KINDS] = {
	"random distinct values, sorted",
	"evenly spaced values, interpolation's best case",
	"values that grow exponentially, interpolation's worst case",
	"sorted values with many duplicates",
	"distinct values in random order (unsorted)",
	"your own values",
};

typedef struct {
	int a[MAX_N];
	int n;
	int kind;
} ARRAY;

static bool arr_sorted(const ARRAY * A) {
	for (int i = 1; i < A->n; i++)
		if (A->a[i - 1] > A->a[i]) return false;
	return true;
}

static int cmp_int(const void * x, const void * y) {
	int a = *(const int *)x, b = *(const int *)y;
	return (a > b) - (a < b);
}

static void arr_sort(ARRAY * A) { qsort(A->a, (size_t)A->n, sizeof(int), cmp_int); }

static bool arr_contains(const ARRAY * A, int v) {
	for (int i = 0; i < A->n; i++)
		if (A->a[i] == v) return true;
	return false;
}

static void arr_minmax(const ARRAY * A, int * mn, int * mx) {
	*mn = *mx = A->n ? A->a[0] : 0;
	for (int i = 1; i < A->n; i++) {
		if (A->a[i] < *mn) *mn = A->a[i];
		if (A->a[i] > *mx) *mx = A->a[i];
	}
}

/* n distinct values from 1..range in random order */
static void arr_distinct(ARRAY * A, int n, int range) {
	int pool[VALUE_MAX];
	if (range > VALUE_MAX) range = VALUE_MAX;
	if (range < n) range = n;
	for (int i = 0; i < range; i++) pool[i] = i + 1;
	for (int i = 0; i < n; i++) {
		int j = i + rng_int(range - i);
		int t = pool[i]; pool[i] = pool[j]; pool[j] = t;
		A->a[i] = pool[i];
	}
}

static void arr_generate(ARRAY * A, int kind, int n) {
	if (n < 2) n = 2;
	if (n > MAX_N) n = MAX_N;
	A->n = n;
	A->kind = kind;
	switch (kind) {
	case D_UNIFORM: {
		int step = 2 + rng_int(3);
		if (step * (n - 1) > VALUE_MAX - 1) step = (VALUE_MAX - 1) / (n - 1);
		if (step < 1) step = 1;
		int room = VALUE_MAX - step * (n - 1);
		int start = 1 + rng_int(room < 5 ? room : 5);
		for (int i = 0; i < n; i++) A->a[i] = start + i * step;
		break;
	}
	case D_SKEWED: {				/* i + M^(i/(n-1)): strictly increasing, ends near 99 */
		double m = VALUE_MAX - n;
		for (int i = 0; i < n; i++)
			A->a[i] = i + (int)floor(pow(m, (double)i / (n - 1)));
		break;
	}
	case D_DUPS: {
		int k = n / 4 + 2, set[MAX_N];
		ARRAY tmp;
		arr_distinct(&tmp, k, VALUE_MAX);
		for (int i = 0; i < k; i++) set[i] = tmp.a[i];
		for (int i = 0; i < n; i++) A->a[i] = set[rng_int(k)];
		arr_sort(A);
		break;
	}
	case D_RANDOM:
		arr_distinct(A, n, n * 3 + 10);
		break;
	default:						/* D_SORTED */
		A->kind = D_SORTED;
		arr_distinct(A, n, n * 3 + 10);
		arr_sort(A);
	}
}

static int digits(int v) {
	int d = v < 0 ? 2 : 1;
	if (v < 0) v = -v;
	while (v >= 10) { v /= 10; d++; }
	return d;
}

/* columns per element when drawn: widest value plus a gap */
static int arr_cell_width(const ARRAY * A) {
	int mn, mx;
	arr_minmax(A, &mn, &mx);
	int w = digits(mn) > digits(mx) ? digits(mn) : digits(mx);
	return (w < 2 ? 2 : w) + 1;
}

/* largest element count that fits cols columns at two-digit width */
static int arr_fit(int cols) {
	int n = (cols - 4) / 3;
	if (n > MAX_N) n = MAX_N;
	if (n < 4) n = 4;
	return n;
}

#endif
