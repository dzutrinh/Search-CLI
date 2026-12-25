/*
 *	TEST.C
 *	------
 *	Test suite for Search-CLI: runs every algorithm without the UI and checks
 *	results, traces, path optimality, rendering widths and the commands.
 *	Usage: search-cli-test [seed]
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */

#include "search-cli.h"

static int g_checks = 0, g_failures = 0;
static const char * g_section = "";

#define CHECK(cond, ...) do { \
	g_checks++; \
	if (!(cond)) { \
		if (++g_failures <= 25) { \
			printf("  FAIL [%s] ", g_section); \
			printf(__VA_ARGS__); \
			printf("\n"); \
		} \
	} \
} while (0)

static void begin(const char * name) {
	g_section = name;
	printf("%-44s", name);
	fflush(stdout);
}

static int g_mark;
static void start_mark(void) { g_mark = g_failures; }
static void end(void) { printf("%s\n", g_failures == g_mark ? "ok" : "FAILED"); }

static void dump(const ARRAY * A) {
	printf("    array:");
	for (int i = 0; i < A->n; i++) printf(" %d", A->a[i]);
	printf("\n");
}

/*---- ARRAY SEARCHES ----------------------*/
static int first_index(const ARRAY * A, int t) {
	for (int i = 0; i < A->n; i++) if (A->a[i] == t) return i;
	return -1;
}

static int ilog2(int n) { int k = 0; while (n > 1) { n >>= 1; k++; } return k; }

static void check_trace(const SALG * al, const ARRAY * A, int t, const TRACE * T) {
	CHECK(T->n >= 2, "%s: trace too short", al->key);
	CHECK(T->v[0].kind == EV_START, "%s: trace does not open with START", al->key);
	const STEP * last = &T->v[T->n - 1];
	CHECK(last->kind == (T->result >= 0 ? EV_FOUND : EV_MISS), "%s t=%d: last step %d does not match result %d",
	      al->key, t, last->kind, T->result);
	CHECK(last->probes == T->probes && last->cmps == T->cmps, "%s: final counters differ from the trace", al->key);
	for (int i = 0; i < T->n; i++) {
		const STEP * s = &T->v[i];
		CHECK(s->p1 >= -1 && s->p1 < A->n && s->p2 >= -1 && s->p2 < A->n, "%s: probe index out of range", al->key);
		CHECK(s->msg[0] != 0, "%s: step %d has no narration", al->key, i);
		if (i) CHECK(s->probes >= T->v[i - 1].probes && s->cmps >= T->v[i - 1].cmps, "%s: counters went down", al->key);
		if (i && s->kind != EV_MISS && al->needs_sorted) {		/* the range never grows, and keeps the answer */
			CHECK(s->lo >= T->v[i - 1].lo || s->kind == EV_RANGE, "%s t=%d: lo moved left at step %d", al->key, t, i);
			int f = first_index(A, t);
			if (f >= 0 && s->kind != EV_FOUND && s->lo <= s->hi) {
				bool inside = false;
				for (int j = s->lo; j <= s->hi; j++) if (A->a[j] == t) inside = true;
				CHECK(inside, "%s t=%d: step %d range [%d,%d] lost the target", al->key, t, i, s->lo, s->hi);
			}
		}
	}
}

static void test_search_results(void) {
	begin("array searches find exactly what is there");
	start_mark();
	TRACE T = {0};
	ARRAY A;
	for (int round = 0; round < 1500; round++) {
		int kind = round % 4 == 3 ? D_DUPS : round % 4;		/* sorted, uniform, skewed, dups */
		arr_generate(&A, kind, 2 + rng_int(MAX_N - 1));
		int mn, mx;
		arr_minmax(&A, &mn, &mx);
		for (int ai = 0; ai < NSALGS; ai++) {
			const SALG * al = &SALGS[ai];
			for (int k = 0; k < 6; k++) {
				int t = mn - 2 + rng_int(mx - mn + 5);
				int r = search_run(al, &A, t, &T);
				int f = first_index(&A, t);
				bool ok = f < 0 ? r == -1 : (r >= 0 && r < A.n && A.a[r] == t);
				CHECK(ok, "%s on %s: target %d gave %d, expected %d", al->key, DATA_NAMES[kind], t, r, f);
				if (!ok && g_failures <= 3) dump(&A);
				if (ai == 2) CHECK(r == f, "leftmost: target %d gave %d, first copy is at %d", t, r, f);
				check_trace(al, &A, t, &T);
			}
		}
	}
	trace_free(&T);
	end();
}

static void test_search_unsorted(void) {
	begin("linear search on unsorted data");
	start_mark();
	TRACE T = {0};
	ARRAY A;
	for (int round = 0; round < 500; round++) {
		arr_generate(&A, D_RANDOM, 2 + rng_int(MAX_N - 1));
		for (int i = 0; i < A.n; i++) {
			int r = search_run(&SALGS[0], &A, A.a[i], &T);
			CHECK(r == i, "linear: a[%d] = %d found at %d", i, A.a[i], r);
			CHECK(T.probes == i + 1, "linear: hit at %d took %d probes", i, T.probes);
		}
		search_run(&SALGS[0], &A, -5, &T);
		CHECK(T.result == -1 && T.probes == A.n, "linear: miss took %d probes for n=%d", T.probes, A.n);
	}
	trace_free(&T);
	end();
}

static void test_search_bounds(void) {
	begin("probe counts stay within known bounds");
	start_mark();
	TRACE T = {0};
	ARRAY A;
	for (int n = 1; n <= MAX_N; n++) {
		A.n = n;
		A.kind = D_UNIFORM;
		for (int i = 0; i < n; i++) A.a[i] = 2 * i + 1;		/* distinct, evenly spaced */
		int jm = 1;
		while ((jm + 1) * (jm + 1) <= n) jm++;
		for (int t = 0; t <= 2 * n + 1; t++) {
			search_run(&SALGS[1], &A, t, &T);
			CHECK(T.probes <= ilog2(n) + 1, "binary n=%d t=%d: %d probes > %d", n, t, T.probes, ilog2(n) + 1);
			search_run(&SALGS[2], &A, t, &T);
			CHECK(T.probes <= ilog2(n) + 2, "leftmost n=%d t=%d: %d probes", n, t, T.probes);
			search_run(&SALGS[3], &A, t, &T);
			CHECK(T.probes <= n / jm + jm + 1, "jump n=%d t=%d: %d probes", n, t, T.probes);
			search_run(&SALGS[4], &A, t, &T);
			CHECK(T.probes <= 3 + 3, "interpolation on uniform n=%d t=%d: %d probes", n, t, T.probes);
			search_run(&SALGS[5], &A, t, &T);
			CHECK(T.probes <= 2 * ilog2(n) + 3, "exponential n=%d t=%d: %d probes", n, t, T.probes);
			search_run(&SALGS[6], &A, t, &T);
			CHECK(T.probes <= ilog2(n) * 3 / 2 + 3, "fibonacci n=%d t=%d: %d probes", n, t, T.probes);
		}
		if (n > 1) {			/* a hit on a[0] costs exponential search exactly one probe */
			search_run(&SALGS[5], &A, A.a[0], &T);
			CHECK(T.probes == 1, "exponential: a[0] took %d probes", T.probes);
		}
	}
	trace_free(&T);
	end();
}

static void test_generators(void) {
	begin("data generators");
	start_mark();
	ARRAY A;
	for (int round = 0; round < 400; round++) {
		int n = 2 + rng_int(MAX_N - 1);
		for (int k = 0; k < D_KINDS - 1; k++) {
			arr_generate(&A, k, n);
			CHECK(A.n == n && A.kind == k, "%s: size %d kind %d", DATA_NAMES[k], A.n, A.kind);
			bool range = true, distinct = true;
			for (int i = 0; i < A.n; i++) {
				if (A.a[i] < 0 || A.a[i] > VALUE_MAX) range = false;
				for (int j = 0; j < i; j++) if (A.a[i] == A.a[j]) distinct = false;
			}
			CHECK(range, "%s n=%d: values outside 0..%d", DATA_NAMES[k], n, VALUE_MAX);
			CHECK(arr_cell_width(&A) == 3, "%s n=%d: cells wider than two digits", DATA_NAMES[k], n);
			if (k != D_RANDOM) CHECK(arr_sorted(&A), "%s n=%d: not sorted", DATA_NAMES[k], n);
			if (k != D_DUPS) CHECK(distinct, "%s n=%d: duplicate values", DATA_NAMES[k], n);
		}
	}
	end();
}

/*---- PATH SEARCHES -----------------------*/
/* reference shortest distances by relaxing until nothing changes */
static int brute_dist(const GRID * g, bool weighted) {
	static int d[GH][GW];
	for (int y = 0; y < g->h; y++) for (int x = 0; x < g->w; x++) d[y][x] = 1 << 29;
	d[g->sy][g->sx] = 0;
	bool changed = true;
	while (changed) {
		changed = false;
		for (int y = 0; y < g->h; y++)
			for (int x = 0; x < g->w; x++) {
				if (!cell_open(g, x, y) || d[y][x] >= 1 << 29) continue;
				for (int k = 0; k < 4; k++) {
					int nx = x + DX[k], ny = y + DY[k];
					if (!cell_open(g, nx, ny)) continue;
					int nd = d[y][x] + (weighted ? cell_cost(g, nx, ny) : 1);
					if (nd < d[ny][nx]) { d[ny][nx] = nd; changed = true; }
				}
			}
	}
	return d[g->gy][g->gx] >= 1 << 29 ? -1 : d[g->gy][g->gx];
}

static void check_path(const GRID * g, const GTRACE * t, const char * key) {
	int px[GW * GH], py[GW * GH], n = 0;
	for (int e = 0; e < t->nev; e++)
		if (t->ev[e].type == GE_PATH) { px[n] = t->ev[e].x; py[n] = t->ev[e].y; n++; }
	CHECK(n == t->moves + 1, "%s: %d path cells for %d moves", key, n, t->moves);
	if (n == 0) return;
	CHECK(px[0] == g->sx && py[0] == g->sy, "%s: path does not start at S", key);
	CHECK(px[n - 1] == g->gx && py[n - 1] == g->gy, "%s: path does not end at G", key);
	int cost = 0;
	for (int i = 1; i < n; i++) {
		CHECK(abs(px[i] - px[i - 1]) + abs(py[i] - py[i - 1]) == 1, "%s: path jumps at %d", key, i);
		CHECK(cell_open(g, px[i], py[i]), "%s: path crosses a wall", key);
		cost += cell_cost(g, px[i], py[i]);
	}
	CHECK(cost == t->cost, "%s: path costs %d, trace says %d", key, cost, t->cost);
}

static void test_paths(void) {
	begin("path searches: valid, complete, optimal");
	start_mark();
	GRID g;
	GTRACE t = {0};
	for (int round = 0; round < 400; round++) {
		int kind = round % G_KINDS;
		grid_generate(&g, kind, 7 + rng_int(GW - 6), 5 + rng_int(GH - 4));
		if (round % 7 == 0)				/* sometimes wall off the goal */
			for (int k = 0; k < 4; k++) {
				int x = g.gx + DX[k], y = g.gy + DY[k];
				if (x >= 0 && y >= 0 && x < g.w && y < g.h) g.c[y][x] = CELL_WALL;
			}
		int moves = brute_dist(&g, false), cost = brute_dist(&g, true);
		for (int i = 0; i < NPALGS; i++) {
			path_run(&g, PALGS[i].id, &t);
			CHECK(t.found == (moves >= 0), "%s on %s: found=%d but reachable=%d", PALGS[i].key, GRID_NAMES[kind], t.found, moves >= 0);
			CHECK(t.nst >= 2 && t.st[t.nst - 1].done == (t.found ? 1 : 2), "%s: trace does not end with a verdict", PALGS[i].key);
			for (int s = 1; s < t.nst; s++)
				CHECK(t.st[s].ev_end >= t.st[s - 1].ev_end, "%s: events go backwards", PALGS[i].key);
			if (!t.found) continue;
			check_path(&g, &t, PALGS[i].key);
			if (PALGS[i].id == P_BFS) CHECK(t.moves == moves, "bfs: %d moves, shortest is %d", t.moves, moves);
			if (PALGS[i].id == P_DIJKSTRA || PALGS[i].id == P_ASTAR)
				CHECK(t.cost == cost, "%s: cost %d, cheapest is %d", PALGS[i].key, t.cost, cost);
			CHECK(t.cost >= cost && t.moves >= moves, "%s: beat the optimum", PALGS[i].key);
		}
	}
	gtrace_free(&t);
	end();
}

static void test_grid_generators(void) {
	begin("grid generators");
	start_mark();
	GRID g;
	for (int round = 0; round < 300; round++) {
		int kind = round % G_KINDS, w = 1 + rng_int(GW + 10), h = 1 + rng_int(GH + 10);
		grid_generate(&g, kind, w, h);
		CHECK(g.w >= 7 && g.w <= GW && g.h >= 5 && g.h <= GH, "%s: size %dx%d", GRID_NAMES[kind], g.w, g.h);
		if (kind == G_MAZE) CHECK((g.w & 1) && (g.h & 1), "maze: even side %dx%d", g.w, g.h);
		CHECK(cell_open(&g, g.sx, g.sy) && cell_open(&g, g.gx, g.gy), "%s: S or G is a wall", GRID_NAMES[kind]);
		CHECK(grid_reachable(&g), "%s: G is not reachable", GRID_NAMES[kind]);
	}
	end();
}

/*---- RENDERING ---------------------------*/
static void check_widths(const LINES * L, int cols, const char * what) {
	for (int i = 0; i < L->n; i++)
		CHECK(vis_width(L->v[i]) <= cols - 1, "%s: line %d is %d columns in a %d-column window", what, i, vis_width(L->v[i]), cols);
}

static void test_rendering(void) {
	begin("frames fit the window");
	start_mark();
	static const int COLS[] = { 50, 80, 120, 200 };
	TRACE T = {0};
	GTRACE gt = {0};
	LINES L = {0};
	for (int c = 0; c < 4; c++) {
		int cols = COLS[c];
		ARRAY A;
		arr_generate(&A, D_SORTED, arr_fit(cols));
		CHECK(A.n * arr_cell_width(&A) + 2 <= cols - 1, "arr_fit(%d) = %d overflows", cols, A.n);
		for (int ai = 0; ai < NSALGS; ai++) {
			search_run(&SALGS[ai], &A, A.a[A.n / 3], &T);
			for (int k = 0; k < T.n; k++) {
				render_array(&L, &A, &T.v[k], k, T.n, cols, 16);
				CHECK(L.n == array_bar_rows(16, true) + 6 && L.n <= 16, "array frame has %d lines", L.n);
				check_widths(&L, cols, SALGS[ai].key);
				lines_clear(&L);
			}
		}
		GRID g;
		grid_generate(&g, G_MUD, (cols - 6) / 2, 12);
		for (int pi = 0; pi < NPALGS; pi++) {
			path_run(&g, PALGS[pi].id, &gt);
			for (int k = 0; k < gt.nst; k += 7) {
				render_grid(&L, &g, &gt, k, cols, 30);
				CHECK(L.n == g.h + 5, "grid frame has %d lines for height %d", L.n, g.h);
				check_widths(&L, cols, PALGS[pi].key);
				lines_clear(&L);
			}
		}
		wrap_text(&L, "A long message with `code spans` and **bold words** that has to wrap over several lines "
		              "without any line getting wider than the window, even with averyveryveryverylongwordthatcannotbreak",
		          cols - 1, "⏺ ", "  ", 2);
		CHECK(L.n >= 2 || cols >= 200, "wrap produced %d lines", L.n);
		check_widths(&L, cols, "wrap");
		lines_clear(&L);
	}
	lines_free(&L);
	trace_free(&T);
	gtrace_free(&gt);
	end();
}

/*---- GRADIENTS ---------------------------*/
static void test_gradients(void) {
	begin("gradients: presets, stops, 256 colors");
	start_mark();
	for (int n = 16; n < 256; n++) CHECK(nearest256(xterm_rgb(n)) == n || xterm_rgb(nearest256(xterm_rgb(n))) == xterm_rgb(n),
	                                     "xterm %d maps to %d", n, nearest256(xterm_rgb(n)));
	unsigned c;
	CHECK(grad_parse_color("#ff8800", &c) && c == 0xff8800, "#ff8800 parsed as %06x", c);
	CHECK(grad_parse_color("ff8800", &c) && c == 0xff8800, "ff8800 parsed as %06x", c);
	CHECK(grad_parse_color("#f80", &c) && c == 0xff8800, "#f80 parsed as %06x", c);
	CHECK(grad_parse_color("196", &c) && c == 0xff0000, "196 parsed as %06x", c);
	CHECK(!grad_parse_color("256", &c) && !grad_parse_color("#12345", &c) && !grad_parse_color("blue", &c), "bad colors accepted");
	bool tc = g_truecolor;
	for (int t = 0; t < 2; t++) {
		g_truecolor = t;
		for (int p = 0; p < NGPRESETS; p++) {
			grad_use_preset(p);
			CHECK(!strcmp(g_grad_name, GPRESETS[p].name) && grad_find(GPRESETS[p].name) == p, "preset %s", GPRESETS[p].name);
			unsigned first = GPRESETS[p].xterm ? xterm_rgb((int)GPRESETS[p].stops[0]) : GPRESETS[p].stops[0];
			CHECK(grad_at(0) == first, "%s starts at %06x, not %06x", GPRESETS[p].name, grad_at(0), first);
			g_grad_rev = true;
			CHECK(grad_at(1) == first, "%s reversed does not end at its first color", GPRESETS[p].name);
			g_grad_rev = false;
			for (int i = 0; i <= 20; i++) {
				int col = shade(i, 20);
				CHECK(t ? (col & TRUECOLOR) != 0 : (col >= 16 && col < 256), "%s shade %d = %x", GPRESETS[p].name, i, col);
				CHECK(strlen(fg(col)) < 24 && strlen(bg(col)) < 24, "escape too long");
			}
		}
	}
	g_truecolor = tc;
	grad_use_preset(0);
	end();
}

/*---- COMMANDS ----------------------------*/
static bool last_bullet_is(int color) {
	for (int i = g_nblocks - 1; i >= 0; i--)
		if (g_blocks[i].kind == B_BULLET) return g_blocks[i].color == color;
	return false;
}

static bool transcript_has(const char * text) {
	for (int i = 0; i < g_nblocks; i++)
		if (strstr(g_blocks[i].text, text)) return true;
	return false;
}

static void run_cmd(const char * line) {
	ui_clear();
	execute(line);
}

static void test_commands(void) {
	begin("commands and plain requests");
	start_mark();
	static const char * OK[] = {
		"/help", "/algos", "/run", "/run binary 42", "/step jump", "/find 10", "/use astar", "/use ternary",
		"/compare", "/compare 30", "/compare path", "/explain", "/explain dijkstra", "/data", "/data uniform 12",
		"/data skewed", "/sort", "/grid", "/grid maze 21x9", "/grid open", "/path", "/path bfs", "/speed",
		"/speed 120", "/theme", "/theme viridis", "/gradient", "/gradient magma", "/gradient plasma reverse", "/gradient reverse", "/gradient #1e3a8a #f59e0b #fef3c7", "/gradient 196 46 21", "/gradient #f80 #08f", "/color", "/color 256", "/color truecolor", "/color 256", "inferno", "/pet", "/pet off", "/pet on", "/seed 9", "/show", "/exp fib", "/run greedy",
		"binary 42", "astar on a maze", "compare all", "explain jump", "interpolation", "find 17", "help",
	};
	for (size_t i = 0; i < sizeof OK / sizeof OK[0]; i++) {
		arr_generate(&g_arr, D_SORTED, 20);
		run_cmd(OK[i]);
		CHECK(g_nblocks > 0, "`%s` said nothing", OK[i]);
		CHECK(!last_bullet_is(C_ERR) || !strncmp(OK[i], "/path", 5) || !strcmp(OK[i], "/run greedy") || !strcmp(OK[i], "astar on a maze"),
		      "`%s` answered with an error", OK[i]);
	}
	static const char * BAD[] = { "/gradient nosuch", "/gradient #ff0000", "/gradient #zzzzzz #000000", "/gradient viridis upside", "/color 16", "/pet maybe", "/frob", "/run nosuch", "/data weird", "/grid huge", "/speed 1", "/theme neon", "/find", "/seed x" };
	for (size_t i = 0; i < sizeof BAD / sizeof BAD[0]; i++) {
		run_cmd(BAD[i]);
		CHECK(last_bullet_is(C_ERR), "`%s` should be an error", BAD[i]);
	}
	arr_generate(&g_arr, D_RANDOM, 20);
	run_cmd("/run binary 5");
	CHECK(last_bullet_is(C_ERR) && transcript_has("needs sorted data"), "binary search accepted unsorted data");
	run_cmd("/data 5 1 4");
	CHECK(g_arr.n == 3 && g_arr.kind == D_CUSTOM && !arr_sorted(&g_arr), "custom data not loaded");
	run_cmd("/run linear 4");
	CHECK(last_bullet_is(C_OK) && transcript_has("index 2"), "linear search on custom data");
	run_cmd("/exit");
	CHECK(g_quit, "/exit did not quit");
	ui_clear();
	end();
}

static bool same_array(const ARRAY * A) { return A->n == g_arr.n && A->kind == g_arr.kind && !memcmp(A->a, g_arr.a, sizeof(int) * (size_t)A->n); }

static const char * plain(const char * s) {			/* s without escape codes */
	static char buf[800];
	size_t n = 0;
	while (*s) {
		if (*s == 27) { s = skip_escape(s); continue; }
		if (n + 1 < sizeof buf) buf[n++] = *s;
		s++;
	}
	buf[n] = 0;
	return buf;
}

static void test_requests(void) {
	begin("plain requests do what they say");
	start_mark();
	/* NULL and 0: stays as it was. Ternary search and greedy are the current algorithms */
	static const struct { const char * ask, * alg, * path, * data, * grid; int n; const char * says; } ASK[] = {
		{ "binary 42", "binary", NULL, NULL, NULL, 0, "for **42** in 24 sorted" },
		{ "Can you find 42 for me?", NULL, NULL, NULL, NULL, 0, "**Ternary search** for **42** in 24 sorted" },
		{ "leftmost binary search for 42", "leftmost", NULL, NULL, NULL, 0, "for **42** in 24 sorted" },
		{ "binary with a random target", "binary", NULL, NULL, NULL, 0, "(random target)" },
		{ "binary on skewed data", "binary", NULL, "skewed", NULL, 24, "in 24 skewed values (random target)" },
		{ "interpolation 42 on uniform data", "interpolation", NULL, "uniform", NULL, 24, "for **42** in 24 uniform" },
		{ "find the first 42 in dups", "leftmost", NULL, "dups", NULL, 24, "for **42** in 24 dups" },
		{ "find 42 in skewed data", NULL, NULL, "skewed", NULL, 24, "for **42** in 24 skewed" },
		{ "binary search on 20 values", "binary", NULL, "sorted", NULL, 20, "in 20 sorted values" },
		{ "linear on random data", "linear", NULL, "random", NULL, 24, "in 24 random values" },
		{ "uniform data", NULL, NULL, "uniform", NULL, 24, "Generated 24 uniform" },
		{ "skewed 30", NULL, NULL, "skewed", NULL, 30, "Generated 30 skewed" },
		{ "30 uniform values", NULL, NULL, "uniform", NULL, 30, "Generated 30 uniform" },
		{ "compare all on uniform data", NULL, NULL, "uniform", NULL, 24, "over every target in 24 uniform" },
		{ "compare 42 on skewed data", NULL, NULL, "skewed", NULL, 24, "searching for **42** in 24 skewed" },
		{ "compare path on mud", NULL, NULL, NULL, "mud", 0, "Every path search on the" },
		{ "a star on a maze", NULL, "astar", NULL, "maze", 0, "**A* search** from S to G" },
		{ "breadth first", NULL, "bfs", NULL, NULL, 0, "**Breadth-first search** from S to G" },
		{ "uniform cost search", NULL, "dijkstra", NULL, NULL, 0, "**Dijkstra's algorithm** from S to G" },
		{ "blah", NULL, NULL, NULL, NULL, 0, "I only speak search" },
	};
	for (size_t i = 0; i < sizeof ASK / sizeof ASK[0]; i++) {
		arr_generate(&g_arr, D_SORTED, 24);
		grid_generate(&g_grid, G_OPEN, 21, 9);
		g_alg = find_salg("ternary");
		g_palg = find_palg("greedy");
		ARRAY before = g_arr;
		run_cmd(ASK[i].ask);
		CHECK(!last_bullet_is(C_ERR), "`%s` answered with an error", ASK[i].ask);
		CHECK(transcript_has(ASK[i].says), "`%s` did not say \"%s\"", ASK[i].ask, ASK[i].says);
		CHECK(g_alg == find_salg(ASK[i].alg ? ASK[i].alg : "ternary"), "`%s` picked %s", ASK[i].ask, SALGS[g_alg].key);
		CHECK(g_palg == find_palg(ASK[i].path ? ASK[i].path : "greedy"), "`%s` picked %s", ASK[i].ask, PALGS[g_palg].key);
		CHECK(!strcmp(GRID_NAMES[g_grid.kind], ASK[i].grid ? ASK[i].grid : "open"), "`%s` made a %s grid", ASK[i].ask, GRID_NAMES[g_grid.kind]);
		CHECK(ASK[i].data ? !strcmp(DATA_NAMES[g_arr.kind], ASK[i].data) && g_arr.n == ASK[i].n : same_array(&before),
		      "`%s` gave %d %s values", ASK[i].ask, g_arr.n, DATA_NAMES[g_arr.kind]);
	}
	arr_generate(&g_arr, D_SORTED, 24);
	for (int i = 0; i < NSALGS + NPALGS; i++) {					/* every search by its full name */
		const char * name = i < NSALGS ? SALGS[i].name : PALGS[i - NSALGS].name;
		char ask[80], want[80];
		ARRAY before = g_arr;
		run_cmd(name);
		CHECK((i < NSALGS ? g_alg == i : g_palg == i - NSALGS) && same_array(&before), "`%s` ran something else", name);
		snprintf(ask, sizeof ask, "explain %s", name);
		snprintf(want, sizeof want, "**%s.**", name);
		run_cmd(ask);
		CHECK(transcript_has(want), "`%s` explained something else", ask);
	}
	arr_generate(&g_arr, D_RANDOM, 20);
	ARRAY sorted = g_arr;
	arr_sort(&sorted);
	run_cmd("sort the array");
	CHECK(!memcmp(sorted.a, g_arr.a, sizeof(int) * 20) && g_arr.n == 20, "\"sort the array\" replaced it");
	run_cmd("Magma reverse");
	CHECK(!strcmp(g_grad_name, "magma") && g_grad_rev, "\"Magma reverse\" gave %s", g_grad_name);
	grad_use_preset(0);
	ui_clear();
	end();
}

static void test_data_command(void) {
	begin("your own values, seeds and the help table");
	start_mark();
	arr_generate(&g_arr, D_SORTED, 24);
	ARRAY before = g_arr;
	static const char * REFUSED[] = { "/data 7 oops", "/data 5 20000 3", "/data skewed 99999" };
	for (int i = 0; i < 3; i++) {
		run_cmd(REFUSED[i]);
		CHECK(last_bullet_is(C_ERR) && same_array(&before), "`%s` should be an error that changes nothing", REFUSED[i]);
	}
	CHECK(transcript_has("out of range"), "99999 was not reported as out of range");
	run_cmd("/data 1000 2000 -9999");
	CHECK(g_arr.n == 3 && g_arr.a[0] == 1000 && g_arr.a[1] == 2000 && g_arr.a[2] == -9999, "your own values were changed");
	run_cmd("/find 2000");
	run_cmd("/run linear 2000");
	CHECK(last_bullet_is(C_OK) && transcript_has("index 1"), "2000 was not found");

	char line[INPUT_MAX + 1] = "/data";
	for (int i = 0; i < 90; i++) strcat(line, i % 2 ? " 3" : " 8");
	run_cmd(line);
	CHECK(g_arr.n == 32 && transcript_has("first 32 of your 90 values: no more fit the window"), "%d of 90 values loaded without a word", g_arr.n);
	int cols = g_cols;
	g_cols = 300;
	run_cmd(line);
	CHECK(g_arr.n == MAX_N && transcript_has("first 64 of your 90 values: the array holds no more"), "%d of 90 values loaded", g_arr.n);
	g_cols = cols;

	run_cmd("/data 1 5000");									/* 5000 absent values: all of the range counts */
	run_cmd("/compare");
	CHECK(transcript_has("a sample of 295 absent ones between 0 and 5001"), "the sample of absent values is not spread out");

	run_cmd("/seed 54321");
	CHECK(last_bullet_is(C_OK) && transcript_has("54321"), "`/seed 54321` was refused");
	run_cmd("/seed 2147483647");
	CHECK(last_bullet_is(C_OK), "the largest seed was refused");
	static const char * NOSEED[] = { "/seed 2147483648", "/seed 99999999999999999999", "/seed -1", "/seed 4x" };
	for (int i = 0; i < 4; i++) { run_cmd(NOSEED[i]); CHECK(last_bullet_is(C_ERR), "`%s` should be an error", NOSEED[i]); }

	run_cmd("/help");
	int rows = 0;
	for (int b = 0; b < g_nblocks; b++)
		for (int i = 0; i < g_blocks[b].raw.n && i < NCMDS; i++) {
			char s[800];
			snprintf(s, sizeof s, "%s", plain(g_blocks[b].raw.v[i]));
			char * d = strstr(s, CMDS[i].desc);
			CHECK(d != NULL, "/help: no description for %s", CMDS[i].name);
			if (d) { *d = 0; CHECK(vis_width(s) == 34, "/help: the text for %s starts in column %d", CMDS[i].name, vis_width(s)); }
			rows++;
		}
	CHECK(rows == NCMDS, "/help lists %d of %d commands", rows, NCMDS);
	ui_clear();
	end();
}

/* the few control codes dyn_write() uses, played on a small screen */
static void play_codes(char scr[][40], int rows, const char * s) {
	int y = 0, x = 0;
	while (*s) {
		if (*s == 27) {
			s = skip_escape(s);
			if (s[-1] == 'B') y++;
			if (s[-1] == 'K' || s[-1] == 'J') scr[y][x] = 0;
			if (s[-1] == 'J') for (int r = y + 1; r < rows; r++) scr[r][0] = 0;
			continue;
		}
		if (*s == '\r') x = 0;
		else if (*s == '\n') y++;
		else { bool end = !scr[y][x]; scr[y][x++] = *s; if (end) scr[y][x] = 0; }
		s++;
	}
}

static void test_screen_updates(void) {
	begin("screen updates leave exactly the new lines");
	start_mark();
	static const char * WORDS[] = { "", "? for shortcuts", "/explain  How an algorithm works", "/exit" };
	for (int round = 0; round < 3000; round++) {
		LINES was = {0}, now = {0};
		SB o = {0};
		char scr[12][40] = {{0}};
		int have = 1 + rng_int(8), n = 1 + rng_int(8);
		for (int i = 0; i < have; i++) { lines_add(&was, WORDS[rng_int(4)]); strcpy(scr[i], was.v[i]); }
		for (int i = 0; i < n; i++) lines_add(&now, i < have && rng_int(3) ? was.v[i] : WORDS[rng_int(4)]);
		dyn_write(&o, &now, &was, have);
		play_codes(scr, 12, sb_str(&o));
		bool ok = true;
		for (int i = 0; i < 12; i++) if (strcmp(scr[i], i < n ? now.v[i] : "")) ok = false;
		CHECK(ok, "%d lines drawn over %d: something is missing or left over", n, have);
		lines_free(&was); lines_free(&now); sb_free(&o);
	}
	end();
}

int main(int argc, char ** argv) {
	unsigned long long seed = argc > 1 ? strtoull(argv[1], NULL, 10) : (unsigned long long)time(NULL) % 100000;
	(void)term_start;					/* the interactive parts are not tested here */
	(void)repl;
	g_color = false;
	g_interactive = false;
	g_mute = true;
	g_cols = 100;
	g_rows = 32;
	app_setup();
	printf("Search-CLI test suite, seed %llu (rerun with: search-cli-test %llu)\n\n", seed, seed);
	rng_seed(seed);
	test_generators();
	test_search_results();
	test_search_unsorted();
	test_search_bounds();
	test_grid_generators();
	test_paths();
	test_rendering();
	test_gradients();
	test_screen_updates();
	test_requests();
	test_data_command();
	test_commands();
	printf("\n%d checks, %d failures\n", g_checks, g_failures);
	return g_failures ? 1 : 0;
}
