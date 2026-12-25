/*
 *	SEARCH.H
 *	--------
 *	Array search algorithms. Each one records a trace of steps (range,
 *	probed indices, counters, narration) that the player animates.
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_SEARCH_H
#define SEARCHCLI_SEARCH_H

enum { EV_START, EV_PROBE, EV_RANGE, EV_FOUND, EV_MISS };

typedef struct {
	int kind;
	int lo, hi;				/* positions that can still hold the target */
	int p1, p2;				/* probed indices, -1 when none */
	int probes, cmps;		/* counters so far */
	int result;				/* index found, -1 otherwise */
	char msg[160];
} STEP;

typedef struct {
	STEP * v;
	int n, cap;
	int result, probes, cmps;
} TRACE;

typedef struct {
	const ARRAY * A;
	int t;					/* target */
	TRACE * T;
	int lo, hi;
	int probes, cmps;
} CTX;

static void trace_free(TRACE * T) {
	free(T->v);
	memset(T, 0, sizeof *T);
}

static void emit(CTX * c, int kind, int p1, int p2, int result, const char * fmt, ...) {
	TRACE * T = c->T;
	if (T->n == T->cap) {
		T->cap = T->cap ? T->cap * 2 : 64;
		T->v = xrealloc(T->v, sizeof(STEP) * (size_t)T->cap);
	}
	STEP * s = &T->v[T->n++];
	s->kind = kind;
	s->lo = c->lo;
	s->hi = c->hi;
	s->p1 = p1;
	s->p2 = p2;
	s->probes = c->probes;
	s->cmps = c->cmps;
	s->result = result;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s->msg, sizeof s->msg, fmt, ap);
	va_end(ap);
}

/* every array read is a probe, every key comparison is counted */
static int rd(CTX * c, int i)  { c->probes++; return c->A->a[i]; }
static bool eq(CTX * c, int v) { c->cmps++; return v == c->t; }
static bool lt(CTX * c, int v) { c->cmps++; return v < c->t; }	/* value below target */
static bool gt(CTX * c, int v) { c->cmps++; return v > c->t; }	/* value above target */

static const char * range_str(CTX * c) {
	static char buf[48];
	if (c->lo > c->hi) snprintf(buf, sizeof buf, "nothing left");
	else snprintf(buf, sizeof buf, "[%d, %d]", c->lo, c->hi);
	return buf;
}

static int found(CTX * c, int i, int v) {
	emit(c, EV_FOUND, i, -1, i, "a[%d] = %d → found **%d** at index %d", i, v, c->t, i);
	return i;
}

static int missing(CTX * c, const char * why) {
	emit(c, EV_MISS, -1, -1, -1, "%s → **%d** is not in the array", why, c->t);
	return -1;
}

/*---- LINEAR ------------------------------*/
static int s_linear(CTX * c) {
	int n = c->A->n;
	c->lo = 0; c->hi = n - 1;
	emit(c, EV_START, -1, -1, -1, "Check every value from the left until one equals %d", c->t);
	for (int i = 0; i < n; i++) {
		int v = rd(c, i);
		if (eq(c, v)) return found(c, i, v);
		c->lo = i + 1;
		emit(c, EV_PROBE, i, -1, -1, "a[%d] = %d ≠ %d → move right", i, v, c->t);
	}
	return missing(c, "Checked all values");
}

/*---- BINARY ------------------------------*/
static int binary_loop(CTX * c) {
	while (c->lo <= c->hi) {
		int lo = c->lo, hi = c->hi, mid = lo + (hi - lo) / 2;
		int v = rd(c, mid);
		if (eq(c, v)) return found(c, mid, v);
		emit(c, EV_PROBE, mid, -1, -1, "mid = (%d + %d) / 2 = %d, a[%d] = %d", lo, hi, mid, mid, v);
		if (lt(c, v)) {
			c->lo = mid + 1;
			emit(c, EV_RANGE, mid, -1, -1, "%d < %d → drop the left half, search %s", v, c->t, range_str(c));
		} else {
			c->hi = mid - 1;
			emit(c, EV_RANGE, mid, -1, -1, "%d > %d → drop the right half, search %s", v, c->t, range_str(c));
		}
	}
	return missing(c, "The range is empty");
}

static int s_binary(CTX * c) {
	c->lo = 0; c->hi = c->A->n - 1;
	emit(c, EV_START, -1, -1, -1, "Probe the middle of %s, keep the half that can hold %d", range_str(c), c->t);
	return binary_loop(c);
}

/*---- LEFTMOST BINARY (LOWER BOUND) -------*/
static int s_leftmost(CTX * c) {
	int n = c->A->n, lo = 0, hi = n;		/* answer lies in [lo, hi], hi = n means "past the end" */
	c->lo = 0; c->hi = n - 1;
	emit(c, EV_START, -1, -1, -1, "Find the first index whose value is ≥ %d, never stopping early", c->t);
	while (lo < hi) {
		int mid = lo + (hi - lo) / 2;
		int v = rd(c, mid);
		emit(c, EV_PROBE, mid, -1, -1, "mid = (%d + %d) / 2 = %d, a[%d] = %d", lo, hi, mid, mid, v);
		if (lt(c, v)) {
			lo = mid + 1;
			c->lo = lo;
			emit(c, EV_RANGE, mid, -1, -1, "%d < %d → the first match is right of %d", v, c->t, mid);
		} else {
			hi = mid;
			c->hi = mid;
			emit(c, EV_RANGE, mid, -1, -1, "%d ≥ %d → the first match is at %d or left of it", v, c->t, mid);
		}
	}
	c->lo = lo;
	c->hi = lo < n ? lo : n - 1;
	if (lo == n) return missing(c, "Every value is smaller");
	int v = rd(c, lo);
	if (eq(c, v)) {
		emit(c, EV_FOUND, lo, -1, lo, "a[%d] = %d → first copy of **%d** is at index %d", lo, v, c->t, lo);
		return lo;
	}
	char why[96];
	snprintf(why, sizeof why, "a[%d] = %d is the first value ≥ %d", lo, v, c->t);
	return missing(c, why);
}

/*---- JUMP --------------------------------*/
static int s_jump(CTX * c) {
	int n = c->A->n, m = 1;
	while ((m + 1) * (m + 1) <= n) m++;		/* block size floor(sqrt(n)) */
	c->lo = 0; c->hi = n - 1;
	emit(c, EV_START, -1, -1, -1, "Jump ahead in blocks of √%d ≈ %d, then scan the block that can hold %d", n, m, c->t);
	int prev = 0, end = m, i, v;
	while (1) {
		i = (end < n ? end : n) - 1;
		v = rd(c, i);
		if (!lt(c, v)) {
			c->lo = prev; c->hi = i;
			emit(c, EV_RANGE, i, -1, -1, "a[%d] = %d ≥ %d → if %d is here, it is in block %s", i, v, c->t, c->t, range_str(c));
			break;
		}
		prev = end;
		c->lo = prev;
		if (prev >= n) {
			emit(c, EV_PROBE, i, -1, -1, "a[%d] = %d < %d and this was the last block", i, v, c->t);
			return missing(c, "Every value is smaller");
		}
		emit(c, EV_PROBE, i, -1, -1, "a[%d] = %d < %d → jump to the next block", i, v, c->t);
		end += m;
	}
	for (int j = prev; j <= c->hi; j++) {
		v = rd(c, j);
		if (eq(c, v)) return found(c, j, v);
		if (gt(c, v)) {
			c->lo = j; c->hi = j - 1;
			char why[64];
			snprintf(why, sizeof why, "a[%d] = %d > %d", j, v, c->t);
			emit(c, EV_PROBE, j, -1, -1, "a[%d] = %d > %d → passed where it would be", j, v, c->t);
			return missing(c, why);
		}
		c->lo = j + 1;
		emit(c, EV_PROBE, j, -1, -1, "a[%d] = %d < %d → step right", j, v, c->t);
	}
	return missing(c, "Scanned the whole block");
}

/*---- INTERPOLATION -----------------------*/
static int s_interpolation(CTX * c) {
	c->lo = 0; c->hi = c->A->n - 1;
	emit(c, EV_START, -1, -1, -1, "Guess where %d sits from the values at both ends of the range", c->t);
	while (c->lo <= c->hi) {
		int lo = c->lo, hi = c->hi;
		int vl = rd(c, lo), vh = rd(c, hi);
		if (gt(c, vl) || lt(c, vh)) {
			char why[96];
			snprintf(why, sizeof why, "%d is outside a[%d..%d] = %d..%d", c->t, lo, hi, vl, vh);
			emit(c, EV_PROBE, lo, hi, -1, "a[%d] = %d, a[%d] = %d", lo, vl, hi, vh);
			return missing(c, why);
		}
		int pos = vh == vl ? lo : lo + (int)((long long)(c->t - vl) * (hi - lo) / (vh - vl));
		int v = rd(c, pos);
		if (eq(c, v)) {
			emit(c, EV_FOUND, pos, -1, pos, "pos = %d + (%d − %d)·(%d − %d)/(%d − %d) = %d → found **%d**",
			     lo, c->t, vl, hi, lo, vh, vl, pos, c->t);
			return pos;
		}
		emit(c, EV_PROBE, pos, -1, -1, "pos = %d + (%d − %d)·(%d − %d)/(%d − %d) = %d, a[%d] = %d",
		     lo, c->t, vl, hi, lo, vh, vl, pos, pos, v);
		if (lt(c, v)) {
			c->lo = pos + 1;
			emit(c, EV_RANGE, pos, -1, -1, "%d < %d → search %s", v, c->t, range_str(c));
		} else {
			c->hi = pos - 1;
			emit(c, EV_RANGE, pos, -1, -1, "%d > %d → search %s", v, c->t, range_str(c));
		}
	}
	return missing(c, "The range is empty");
}

/*---- EXPONENTIAL -------------------------*/
static int s_exponential(CTX * c) {
	int n = c->A->n;
	c->lo = 0; c->hi = n - 1;
	emit(c, EV_START, -1, -1, -1, "Double a bound 1, 2, 4, 8 … until a[bound] ≥ %d, then binary-search behind it", c->t);
	int v = rd(c, 0);
	if (eq(c, v)) return found(c, 0, v);
	c->lo = 1;
	emit(c, EV_PROBE, 0, -1, -1, "a[0] = %d ≠ %d → start doubling", v, c->t);
	int b = 1;
	while (b < n) {
		v = rd(c, b);
		if (!lt(c, v)) {
			emit(c, EV_PROBE, b, -1, -1, "a[%d] = %d ≥ %d → stop doubling", b, v, c->t);
			break;
		}
		c->lo = b + 1;
		emit(c, EV_PROBE, b, -1, -1, "a[%d] = %d < %d → double the bound to %d", b, v, c->t, b * 2);
		b *= 2;
	}
	c->lo = b / 2 + 1;
	c->hi = b < n ? b : n - 1;
	emit(c, EV_RANGE, -1, -1, -1, "Binary search between the last two bounds: %s", range_str(c));
	return binary_loop(c);
}

/*---- FIBONACCI ---------------------------*/
static int s_fibonacci(CTX * c) {
	int n = c->A->n, f2 = 0, f1 = 1, f = 1;
	while (f < n) { f2 = f1; f1 = f; f = f1 + f2; }
	c->lo = 0; c->hi = n - 1;
	emit(c, EV_START, -1, -1, -1, "Split at Fibonacci offsets: the smallest Fibonacci number ≥ %d is %d", n, f);
	int off = -1, v;
	while (f > 1) {
		int i = off + f2 < n - 1 ? off + f2 : n - 1;
		v = rd(c, i);
		if (eq(c, v)) return found(c, i, v);
		emit(c, EV_PROBE, i, -1, -1, "i = min(%d + %d, %d) = %d, a[%d] = %d", off, f2, n - 1, i, i, v);
		if (lt(c, v)) {
			f = f1; f1 = f2; f2 = f - f1;
			off = i;
			c->lo = i + 1;
			emit(c, EV_RANGE, i, -1, -1, "%d < %d → move right, next split uses F = %d", v, c->t, f);
		} else {
			f = f2; f1 = f1 - f2; f2 = f - f1;
			c->hi = i - 1;
			emit(c, EV_RANGE, i, -1, -1, "%d > %d → move left, next split uses F = %d", v, c->t, f);
		}
	}
	if (f1 && off + 1 < n) {
		v = rd(c, off + 1);
		if (eq(c, v)) return found(c, off + 1, v);
		c->lo = c->hi + 1;
		emit(c, EV_PROBE, off + 1, -1, -1, "a[%d] = %d ≠ %d", off + 1, v, c->t);
	}
	return missing(c, "No Fibonacci split left");
}

/*---- TERNARY -----------------------------*/
static int s_ternary(CTX * c) {
	c->lo = 0; c->hi = c->A->n - 1;
	emit(c, EV_START, -1, -1, -1, "Probe two points that cut %s into thirds, keep the third that can hold %d", range_str(c), c->t);
	while (c->lo <= c->hi) {
		int lo = c->lo, hi = c->hi;
		int m1 = lo + (hi - lo) / 3, m2 = hi - (hi - lo) / 3;
		int v1 = rd(c, m1);
		if (eq(c, v1)) return found(c, m1, v1);
		int v2 = rd(c, m2);
		if (eq(c, v2)) return found(c, m2, v2);
		emit(c, EV_PROBE, m1, m2, -1, "m1 = %d, m2 = %d: a[m1] = %d, a[m2] = %d", m1, m2, v1, v2);
		if (gt(c, v1)) {
			c->hi = m1 - 1;
			emit(c, EV_RANGE, m1, m2, -1, "%d < %d → keep the left third %s", c->t, v1, range_str(c));
		} else if (lt(c, v2)) {
			c->lo = m2 + 1;
			emit(c, EV_RANGE, m1, m2, -1, "%d > %d → keep the right third %s", c->t, v2, range_str(c));
		} else {
			c->lo = m1 + 1; c->hi = m2 - 1;
			emit(c, EV_RANGE, m1, m2, -1, "%d < %d < %d → keep the middle third %s", v1, c->t, v2, range_str(c));
		}
	}
	return missing(c, "The range is empty");
}

/*---- REGISTRY ----------------------------*/
typedef struct {
	const char * key;
	const char * aliases;		/* space separated, padded with spaces */
	const char * name;
	int (*fn)(CTX *);
	bool needs_sorted;
	const char * best, * avg, * worst;
	const char * verb;
	const char * summary;
	const char * hint;
	const char * pseudo[9];
} SALG;

static const SALG SALGS[] = {
	{ "linear", " lin sequential scan ", "Linear search", s_linear, false,
	  "O(1)", "O(n)", "O(n)", "Scanning",
	  "Checks every element from left to right until it finds the target. The only search here that works on unsorted data.",
	  "Worst case reads all n values; on average a hit reads about half of them.",
	  { "for i ← 0 to n − 1:", "    if a[i] = t: return i", "return −1" } },
	{ "binary", " bin bsearch half ", "Binary search", s_binary, true,
	  "O(1)", "O(log n)", "O(log n)", "Bisecting",
	  "Probes the middle of the remaining range and throws away the half that cannot hold the target. Each probe halves the range.",
	  "At most ⌊log₂ n⌋ + 1 probes.",
	  { "lo ← 0, hi ← n − 1", "while lo ≤ hi:", "    mid ← (lo + hi) / 2", "    if a[mid] = t: return mid",
	    "    if a[mid] < t: lo ← mid + 1", "    else:          hi ← mid − 1", "return −1" } },
	{ "leftmost", " lower lowerbound lower_bound first leftmostbinary ", "Leftmost binary search", s_leftmost, true,
	  "O(log n)", "O(log n)", "O(log n)", "Narrowing",
	  "Binary search that never stops early: it narrows to the first position whose value is ≥ the target, so with duplicates it returns the first copy.",
	  "Always about log₂ n probes, hit or miss. Try it on `/data dups`.",
	  { "lo ← 0, hi ← n", "while lo < hi:", "    mid ← (lo + hi) / 2", "    if a[mid] < t: lo ← mid + 1",
	    "    else:          hi ← mid", "if lo < n and a[lo] = t: return lo", "return −1" } },
	{ "jump", " block sqrt ", "Jump search", s_jump, true,
	  "O(1)", "O(√n)", "O(√n)", "Jumping",
	  "Jumps ahead √n elements at a time until it passes the target, then scans back through that one block. Useful when jumping back is expensive.",
	  "About 2√n probes in the worst case.",
	  { "m ← ⌊√n⌋, prev ← 0", "while a[min(prev + m, n) − 1] < t:", "    prev ← prev + m", "    if prev ≥ n: return −1",
	    "for i ← prev to min(prev + m, n) − 1:", "    if a[i] = t: return i", "    if a[i] > t: return −1", "return −1" } },
	{ "interpolation", " interp interpolate phonebook ", "Interpolation search", s_interpolation, true,
	  "O(1)", "O(log log n)", "O(n)", "Interpolating",
	  "Guesses where the target should be from its value, the way you open a phone book near S for Smith. Fast on evenly spread values, slow on skewed ones.",
	  "Compare `/data uniform` with `/data skewed` to see both extremes.",
	  { "lo ← 0, hi ← n − 1", "while lo ≤ hi and a[lo] ≤ t ≤ a[hi]:", "    pos ← lo + (t − a[lo])·(hi − lo)/(a[hi] − a[lo])",
	    "    if a[pos] = t: return pos", "    if a[pos] < t: lo ← pos + 1", "    else:          hi ← pos − 1", "return −1" } },
	{ "exponential", " exp galloping doubling ", "Exponential search", s_exponential, true,
	  "O(1)", "O(log i)", "O(log n)", "Galloping",
	  "Doubles a bound (1, 2, 4, 8, …) until it passes the target, then binary-searches the last stretch. Good when the target is near the front or the size is unknown.",
	  "About 2·log₂ i probes, where i is the target's index: cheap near the front.",
	  { "if a[0] = t: return 0", "b ← 1", "while b < n and a[b] < t:", "    b ← 2·b",
	    "binary search a[b/2 + 1 .. min(b, n − 1)]" } },
	{ "fibonacci", " fib ", "Fibonacci search", s_fibonacci, true,
	  "O(1)", "O(log n)", "O(log n)", "Splitting",
	  "Splits the range at Fibonacci numbers instead of halves, so split points need only addition and subtraction, never division.",
	  "About log_φ n ≈ 1.44·log₂ n probes.",
	  { "F ← smallest Fibonacci ≥ n, off ← −1", "while F > 1:", "    i ← min(off + F(k−2), n − 1)",
	    "    if a[i] < t: F ← F(k−1), off ← i", "    if a[i] > t: F ← F(k−2)", "    else: return i",
	    "check a[off + 1]" } },
	{ "ternary", " tern thirds ", "Ternary search", s_ternary, true,
	  "O(1)", "O(log₃ n)", "O(log₃ n)", "Trisecting",
	  "Probes two points that cut the range into thirds. Fewer rounds than binary search but two probes per round, so it usually reads more values.",
	  "⌈log₃ n⌉ rounds of up to 2 probes: more probes than binary search.",
	  { "lo ← 0, hi ← n − 1", "while lo ≤ hi:", "    m1 ← lo + (hi − lo)/3, m2 ← hi − (hi − lo)/3",
	    "    if a[m1] = t or a[m2] = t: return it", "    if t < a[m1]: hi ← m1 − 1",
	    "    elif t > a[m2]: lo ← m2 + 1", "    else: lo ← m1 + 1, hi ← m2 − 1", "return −1" } },
};
#define NSALGS ((int)(sizeof SALGS / sizeof SALGS[0]))

static int search_run(const SALG * al, const ARRAY * A, int t, TRACE * T) {
	CTX c = { A, t, T, 0, A->n - 1, 0, 0 };
	T->n = 0;
	T->result = al->fn(&c);
	T->probes = c.probes;
	T->cmps = c.cmps;
	return T->result;
}

#endif
