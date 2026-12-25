/*
 *	CMDS.H
 *	------
 *	Slash commands, plain-language requests, autocomplete, the line editor
 *	and the read-eval loop
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_CMDS_H
#define SEARCHCLI_CMDS_H

#include <ctype.h>

/*---- APP STATE ---------------------------*/
static ARRAY g_arr;
static GRID g_grid;
static int g_alg = 1;					/* current array algorithm (binary) */
static int g_palg = 3;					/* current path algorithm (A*) */
static bool g_quit = false;

/* input line, menu, history */
#define INPUT_MAX	400
#define MAX_ARGS	(INPUT_MAX / 2 + 1)		/* a full line of one-letter words */
#define HIST_MAX	100
static char g_in[INPUT_MAX + 1];
static int g_len = 0, g_cur = 0, g_sel = 0;
static bool g_show_help = false;
static long long g_ctrlc_at = 0;
static char * g_hist[HIST_MAX];
static int g_nhist = 0, g_hpos = 0;
static char g_hsave[INPUT_MAX + 1];

/*---- LOOKUPS -----------------------------*/
static bool word_in(const char * list, const char * w) {
	char pat[48];
	if (strlen(w) > 40) return false;
	snprintf(pat, sizeof pat, " %s ", w);
	return strstr(list, pat) != NULL;
}

static bool has_prefix(const char * s, const char * pre) {
	while (*pre) if (tolower((unsigned char)*s++) != tolower((unsigned char)*pre++)) return false;
	return true;
}

static void lower(char * d, const char * s, size_t n) {
	size_t i = 0;
	for (; s[i] && i + 1 < n; i++) d[i] = (char)tolower((unsigned char)s[i]);
	d[i] = 0;
}

/* exact key, alias, then unique prefix of at least 3 letters */
static int find_salg(const char * s) {
	char w[48];
	lower(w, s, sizeof w);
	for (int i = 0; i < NSALGS; i++)
		if (!strcmp(w, SALGS[i].key) || word_in(SALGS[i].aliases, w)) return i;
	int hit = -1;
	if (strlen(w) >= 3)
		for (int i = 0; i < NSALGS; i++)
			if (has_prefix(SALGS[i].key, w)) { if (hit >= 0) return -1; hit = i; }
	return hit;
}

static int find_palg(const char * s) {
	char w[48];
	lower(w, s, sizeof w);
	for (int i = 0; i < NPALGS; i++)
		if (!strcmp(w, PALGS[i].key) || word_in(PALGS[i].aliases, w)) return i;
	int hit = -1;
	if (strlen(w) >= 3)
		for (int i = 0; i < NPALGS; i++)
			if (has_prefix(PALGS[i].key, w)) { if (hit >= 0) return -1; hit = i; }
	return hit;
}

static int name_index(const char * w, const char * const * names, int n) {
	for (int i = 0; i < n; i++) if (!strcmp(w, names[i])) return i;
	return -1;
}

static int find_name(const char * s, const char * const * names, int n) {
	int hit = name_index(s, names, n);
	if (hit >= 0) return hit;
	for (int i = 0; i < n; i++)
		if (has_prefix(names[i], s)) { if (hit >= 0) return -1; hit = i; }
	return hit;
}

static bool parse_int(const char * s, int * v) {
	char * end;
	long x = strtol(s, &end, 10);
	if (end == s || *end || x < -9999 || x > 9999) return false;
	*v = (int)x;
	return true;
}

/* a whole number of any size, to tell "out of range" from "not a number" */
static bool is_number(const char * s) {
	if (*s == '-' || *s == '+') s++;
	return *s && strspn(s, "0123456789") == strlen(s);
}

/* the same range as --seed */
static bool parse_seed(const char * s, unsigned long * seed) {
	char * end;
	errno = 0;
	long x = strtol(s, &end, 10);
	if (end == s || *end || errno || x < 0 || x > 2147483647L) return false;
	*seed = (unsigned long)x;
	return true;
}

/*---- SHARED VIEWS ------------------------*/
static int frame_rows(void) { return g_interactive ? g_rows - 8 : 18; }

static void show_array(void) {
	LINES fr = {0};
	render_array(&fr, &g_arr, NULL, 0, 0, g_cols, frame_rows());
	say_raw(&fr);
	lines_free(&fr);
}

static void show_grid(void) {
	LINES fr = {0};
	render_grid(&fr, &g_grid, NULL, 0, g_cols, frame_rows());
	say_raw(&fr);
	lines_free(&fr);
}

static void grid_fit(int * w, int * h) {
	*w = (g_cols - 6) / 2;
	*h = (g_interactive ? g_rows : 30) - 14 - pet_extra_rows();
	if (*w > 48) *w = 48;
	if (*h > 21) *h = 21;
}

static int pick_target(void) {
	int mn, mx;
	arr_minmax(&g_arr, &mn, &mx);
	if (rng_int(4) == 0)			/* now and then, a value that is not there */
		for (int tries = 0; tries < 50; tries++) {
			int v = mn - 1 + rng_int(mx - mn + 3);
			if (!arr_contains(&g_arr, v)) return v;
		}
	return g_arr.a[rng_int(g_arr.n)];
}

static const char * data_label(void) {
	return g_arr.kind == D_CUSTOM ? (arr_sorted(&g_arr) ? "custom sorted" : "custom unsorted") : DATA_NAMES[g_arr.kind];
}

/*---- RUNNING SEARCHES --------------------*/
static void frame_array(const PLAYER * p, int k, int cols, int maxrows, LINES * out) {
	const TRACE * T = p->data;
	render_array(out, &g_arr, &T->v[k], k, T->n, cols, maxrows);
}

static void frame_grid(const PLAYER * p, int k, int cols, int maxrows, LINES * out) {
	render_grid(out, &g_grid, p->data, k, cols, maxrows);
}

static void run_array(int ai, bool has_target, int t, bool step) {
	const SALG * al = &SALGS[ai];
	g_alg = ai;
	if (al->needs_sorted && !arr_sorted(&g_arr)) {
		say(C_ERR, "%s needs sorted data, and the current array is not sorted. Run `/sort` or `/data sorted`, or try `/run linear`.", al->name);
		return;
	}
	if (!has_target) t = pick_target();
	TRACE T = {0};
	search_run(al, &g_arr, t, &T);
	say(C_TEXT, "**%s** for **%d** in %d %s values%s", al->name, t, g_arr.n, data_label(),
	    has_target ? "" : " (random target)");
	ui_flush();
	PLAYER p = { T.n, 0, false, al->verb, frame_array, &T };
	bool done = ui_play(&p, step);
	LINES fr = {0};
	render_array(&fr, &g_arr, &T.v[p.k], p.k, T.n, g_cols, frame_rows());
	say_raw(&fr);
	lines_free(&fr);
	if (!done) {
		say(C_WARN, "Stopped at step %d of %d.", p.k + 1, T.n);
		pet_say("hoo?", 2500);
	} else if (T.result >= 0) {
		say(C_OK, "Found **%d** at index %d after %d probes and %d comparisons.", t, T.result, T.probes, T.cmps);
		pet_set(PM_FOUND, "found it!", 4000);
	} else {
		say(C_WARN, "**%d** is not in the array. It took %d probes and %d comparisons to be sure.", t, T.probes, T.cmps);
		pet_set(PM_MISS, "not here…", 4000);
	}
	if (done) say_more("%s", al->hint);
	trace_free(&T);
}

static void run_path(int pi, bool step) {
	const PALG * al = &PALGS[pi];
	g_palg = pi;
	GTRACE T = {0};
	path_run(&g_grid, al->id, &T);
	say(C_TEXT, "**%s** from S to G on the %d×%d %s grid", al->name, g_grid.w, g_grid.h, GRID_NAMES[g_grid.kind]);
	ui_flush();
	PLAYER p = { T.nst, 0, false, al->verb, frame_grid, &T };
	bool done = ui_play(&p, step);
	LINES fr = {0};
	render_grid(&fr, &g_grid, &T, p.k, g_cols, frame_rows());
	say_raw(&fr);
	lines_free(&fr);
	if (!done) {
		say(C_WARN, "Stopped at step %d of %d.", p.k + 1, T.nst);
		pet_say("hoo?", 2500);
	} else if (T.found) {
		say(C_OK, "Path found: **%d** moves costing **%d**, with %d of %d open cells expanded.",
		    T.moves, T.cost, T.expanded, grid_open_cells(&g_grid));
		pet_set(PM_FOUND, "a path!", 4000);
	} else {
		say(C_ERR, "No path: G is walled off. %d cells expanded.", T.expanded);
		pet_set(PM_MISS, "walled in…", 4000);
	}
	if (done) say_more("%s", al->hint);
	gtrace_free(&T);
}

/*---- COMMANDS ----------------------------*/
typedef void (*CMDFN)(int argc, char ** argv);
enum { COMP_NONE, COMP_ALGS, COMP_PATHS, COMP_DATA, COMP_GRID, COMP_THEME, COMP_COMPARE, COMP_ONOFF, COMP_COLOR };
typedef struct { const char * name, * args, * desc; CMDFN fn; int comp; } CMD;

static void cmd_help(int argc, char ** argv);
static void cmd_algos(int argc, char ** argv);
static void cmd_run(int argc, char ** argv);
static void cmd_step(int argc, char ** argv);
static void cmd_find(int argc, char ** argv);
static void cmd_use(int argc, char ** argv);
static void cmd_compare(int argc, char ** argv);
static void cmd_explain(int argc, char ** argv);
static void cmd_data(int argc, char ** argv);
static void cmd_sort(int argc, char ** argv);
static void cmd_grid(int argc, char ** argv);
static void cmd_path(int argc, char ** argv);
static void cmd_speed(int argc, char ** argv);
static void cmd_gradient(int argc, char ** argv);
static void cmd_color(int argc, char ** argv);
static void cmd_seed(int argc, char ** argv);
static void cmd_clear(int argc, char ** argv);
static void cmd_pet(int argc, char ** argv);
static void cmd_exit(int argc, char ** argv);

static const CMD CMDS[] = {
	{ "/run",     "[algo] [target]",   "Run a search and watch it",                 cmd_run,     COMP_ALGS },
	{ "/step",    "[algo] [target]",   "Walk through a search one step at a time",  cmd_step,    COMP_ALGS },
	{ "/find",    "<target>",          "Search for a value with the current algorithm", cmd_find, COMP_NONE },
	{ "/compare", "[target|all|path]", "Run every algorithm on the same input",     cmd_compare, COMP_COMPARE },
	{ "/explain", "[algo]",            "How an algorithm works, its cost, pseudocode", cmd_explain, COMP_ALGS },
	{ "/algos",   "",                  "List every algorithm",                      cmd_algos,   COMP_NONE },
	{ "/use",     "<algo>",            "Pick the current array or path algorithm",  cmd_use,     COMP_ALGS },
	{ "/data",    "[kind] [n] | v1 v2 …", "Show or make the array to search",       cmd_data,    COMP_DATA },
	{ "/sort",    "",                  "Sort the current array",                    cmd_sort,    COMP_NONE },
	{ "/grid",    "[kind] [WxH]",      "Show or make the grid for path search",     cmd_grid,    COMP_GRID },
	{ "/path",    "[algo]",            "Run a path search on the grid",             cmd_path,    COMP_PATHS },
	{ "/speed",   "[ms]",              "Animation delay per step",                  cmd_speed,   COMP_NONE },
	{ "/gradient", "[preset|colors…]", "Color gradient for bars and visited cells", cmd_gradient, COMP_THEME },
	{ "/color",   "[truecolor|256]",   "Use 24-bit or 256-color gradients",         cmd_color,   COMP_COLOR },
	{ "/seed",    "<n>",               "Make new data reproducible",                cmd_seed,    COMP_NONE },
	{ "/pet",     "[on|off]",          "Show or hide Hoot, the owl above the prompt", cmd_pet,   COMP_ONOFF },
	{ "/clear",   "",                  "Clear the conversation",                    cmd_clear,   COMP_NONE },
	{ "/help",    "",                  "Show help",                                 cmd_help,    COMP_NONE },
	{ "/exit",    "",                  "Quit Search-CLI",                            cmd_exit,    COMP_NONE },
};
#define NCMDS ((int)(sizeof CMDS / sizeof CMDS[0]))

static void cmd_help(int argc, char ** argv) {
	(void)argc; (void)argv;
	say(C_TEXT, "Search-CLI animates search algorithms: 8 that look up a value in an array and 5 that find a path across a grid. Type a slash command or just ask, e.g. `binary 42`, `astar on a maze`, `compare all`, `explain jump`.");
	LINES L = {0};
	SB b = {0};
	for (int i = 0; i < NCMDS; i++) {
		SB c = {0};
		sb_printf(&c, "%s %s", CMDS[i].name, CMDS[i].args);
		sb_printf(&b, "    %s", fg(C_CODE));
		sb_cell(&b, sb_str(&c), 30);
		sb_printf(&b, "%s%s", fg(C_MUTED), CMDS[i].desc);
		lines_take(&L, &b);
		sb_free(&c);
	}
	lines_add(&L, "");
	sb_printf(&b, "    %sDuring playback: space pause · ←/→ step · home/end · +/- speed · enter finish · esc stop", fg(C_DIM));
	lines_take(&L, &b);
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
}

static void cmd_algos(int argc, char ** argv) {
	(void)argc; (void)argv;
	say(C_TEXT, "Array search (`/run <algo> <value>`), current: **%s**", SALGS[g_alg].name);
	LINES L = {0};
	SB b = {0};
	sb_printf(&b, "    %s%-14s %-24s %-9s %-13s %-10s %s", fg(C_DIM), "key", "name", "best", "average", "worst", "sorted");
	lines_take(&L, &b);
	for (int i = 0; i < NSALGS; i++) {
		const SALG * a = &SALGS[i];
		sb_printf(&b, "    %s%-14s %s%-24s %s", fg(C_CODE), a->key, fg(C_TEXT), a->name, fg(C_MUTED));
		sb_cell(&b, a->best, 10);
		sb_cell(&b, a->avg, 14);
		sb_cell(&b, a->worst, 11);
		sb_puts(&b, a->needs_sorted ? "yes" : "no");
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_clear(&L);
	say(C_TEXT, "Path search (`/path <algo>`), current: **%s**", PALGS[g_palg].name);
	sb_printf(&b, "    %s%-14s %-26s %-18s %s", fg(C_DIM), "key", "name", "time", "path it finds");
	lines_take(&L, &b);
	for (int i = 0; i < NPALGS; i++) {
		const PALG * a = &PALGS[i];
		sb_printf(&b, "    %s%-14s %s%-26s %s%-18s %s", fg(C_CODE), a->key, fg(C_TEXT), a->name,
		          fg(C_MUTED), a->complexity, strcmp(a->optimal, "no") ? a->optimal : "any path");
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
}

/* shared by /run and /step: [algo] [target] in any order */
static void run_args(int argc, char ** argv, bool step) {
	int ai = -1, pi = -1, t = 0;
	bool has_t = false;
	for (int i = 0; i < argc; i++) {
		int v, a;
		if (parse_int(argv[i], &v)) { t = v; has_t = true; }
		else if ((a = find_salg(argv[i])) >= 0) ai = a;
		else if ((a = find_palg(argv[i])) >= 0) pi = a;
		else {
			say(C_ERR, "I don't know `%s`. `/algos` lists the algorithms.", argv[i]);
			return;
		}
	}
	if (pi >= 0 && ai < 0) run_path(pi, step);
	else run_array(ai >= 0 ? ai : g_alg, has_t, t, step);
}

static void cmd_run(int argc, char ** argv)  { run_args(argc, argv, false); }
static void cmd_step(int argc, char ** argv) { run_args(argc, argv, true); }

static void cmd_find(int argc, char ** argv) {
	int t;
	if (argc < 1 || !parse_int(argv[0], &t)) {
		say(C_ERR, "Usage: `/find <value>`, for example `/find 42`.");
		return;
	}
	run_array(g_alg, true, t, false);
}

static void cmd_use(int argc, char ** argv) {
	int a;
	if (argc < 1) {
		say(C_TEXT, "Current algorithms: **%s** for arrays, **%s** for grids.", SALGS[g_alg].name, PALGS[g_palg].name);
	} else if ((a = find_salg(argv[0])) >= 0) {
		g_alg = a;
		say(C_OK, "Array searches now use **%s**.", SALGS[a].name);
	} else if ((a = find_palg(argv[0])) >= 0) {
		g_palg = a;
		say(C_OK, "Path searches now use **%s**.", PALGS[a].name);
	} else {
		say(C_ERR, "I don't know `%s`. `/algos` lists the algorithms.", argv[0]);
	}
}

static void bar(SB * b, int v, int max, int width, int color) {
	int len = max > 0 ? (v * width + max - 1) / max : 0;
	sb_puts(b, fg(color));
	sb_rep(b, "█", len);
}

static void compare_target(int t) {
	int probes[NSALGS], cmps[NSALGS], res[NSALGS], best = 1 << 30, worst = 0, skipped = 0;
	bool sorted = arr_sorted(&g_arr);
	TRACE T = {0};
	for (int i = 0; i < NSALGS; i++) {
		if (SALGS[i].needs_sorted && !sorted) { probes[i] = -1; skipped++; continue; }
		res[i] = search_run(&SALGS[i], &g_arr, t, &T);
		probes[i] = T.probes;
		cmps[i] = T.cmps;
		if (probes[i] < best) best = probes[i];
		if (probes[i] > worst) worst = probes[i];
	}
	trace_free(&T);
	say(C_TEXT, "Every algorithm searching for **%d** in %d %s values", t, g_arr.n, data_label());
	LINES L = {0};
	SB b = {0};
	sb_printf(&b, "    %s%-24s %-8s %6s %6s", fg(C_DIM), "algorithm", "result", "probes", "cmps");
	lines_take(&L, &b);
	for (int i = 0; i < NSALGS; i++) {
		if (probes[i] < 0) continue;
		char r[16];
		if (res[i] >= 0) snprintf(r, sizeof r, "a[%d]", res[i]); else snprintf(r, sizeof r, "miss");
		sb_printf(&b, "    %s%-24s %s%-8s %6d %6d  ", fg(probes[i] == best ? C_OK : C_TEXT), SALGS[i].name,
		          fg(C_MUTED), r, probes[i], cmps[i]);
		bar(&b, probes[i], worst, 24, probes[i] == best ? C_OK : C_ACCENT);
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
	if (skipped) say_more("Skipped %d algorithms that need sorted data. `/sort` sorts the array.", skipped);
}

static void compare_all(void) {
	enum { MAX_MISS = 300 };
	int mn, mx, nhit = 0, nmiss = 0;
	int vals[MAX_N], miss[MAX_MISS];
	arr_minmax(&g_arr, &mn, &mx);
	for (int i = 0; i < g_arr.n; i++) {		/* distinct present values */
		bool dup = false;
		for (int j = 0; j < nhit; j++) if (vals[j] == g_arr.a[i]) dup = true;
		if (!dup) vals[nhit++] = g_arr.a[i];
	}
	int absent = mx - mn + 3 - nhit, step = (absent + MAX_MISS - 1) / MAX_MISS, seen = 0;
	for (int v = mn - 1; v <= mx + 1; v++)	/* all absent values, or evenly spread ones when there are many */
		if (!arr_contains(&g_arr, v) && seen++ % step == 0) miss[nmiss++] = v;
	bool sorted = arr_sorted(&g_arr);
	double havg[NSALGS], mavg[NSALGS], top = 0;
	int worst[NSALGS], skipped = 0;
	TRACE T = {0};
	for (int i = 0; i < NSALGS; i++) {
		if (SALGS[i].needs_sorted && !sorted) { havg[i] = -1; skipped++; continue; }
		long hs = 0, ms = 0;
		worst[i] = 0;
		for (int j = 0; j < nhit; j++) {
			search_run(&SALGS[i], &g_arr, vals[j], &T);
			hs += T.probes;
			if (T.probes > worst[i]) worst[i] = T.probes;
		}
		for (int j = 0; j < nmiss; j++) {
			search_run(&SALGS[i], &g_arr, miss[j], &T);
			ms += T.probes;
			if (T.probes > worst[i]) worst[i] = T.probes;
		}
		havg[i] = nhit ? (double)hs / nhit : 0;
		mavg[i] = nmiss ? (double)ms / nmiss : 0;
		if (havg[i] > top) top = havg[i];
	}
	trace_free(&T);
	double best = 1e9;
	for (int i = 0; i < NSALGS; i++) if (havg[i] >= 0 && havg[i] < best) best = havg[i];
	say(C_TEXT, "Average probes over every target in %d %s values", g_arr.n, data_label());
	LINES L = {0};
	SB b = {0};
	sb_printf(&b, "    %s%-24s %8s %8s %6s  %s", fg(C_DIM), "algorithm", "hit avg", "miss avg", "worst", "hit avg");
	lines_take(&L, &b);
	for (int i = 0; i < NSALGS; i++) {
		if (havg[i] < 0) continue;
		bool win = havg[i] <= best + 1e-9;
		sb_printf(&b, "    %s%-24s %s%8.2f %8.2f %6d  ", fg(win ? C_OK : C_TEXT), SALGS[i].name, fg(C_MUTED),
		          havg[i], mavg[i], worst[i]);
		bar(&b, (int)(havg[i] * 10 + 0.5), (int)(top * 10 + 0.5), 24, win ? C_OK : C_ACCENT);
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
	say_more("%d present values and %s%d absent ones between %d and %d.%s", nhit, step > 1 ? "a sample of " : "", nmiss, mn - 1, mx + 1,
	         skipped ? " Algorithms that need sorted data were skipped." : "");
}

static void compare_paths(void) {
	GTRACE T = {0};
	int moves[NPALGS], cost[NPALGS], exp[NPALGS], top = 1;
	bool found[NPALGS];
	for (int i = 0; i < NPALGS; i++) {
		path_run(&g_grid, PALGS[i].id, &T);
		moves[i] = T.moves; cost[i] = T.cost; exp[i] = T.expanded; found[i] = T.found;
		if (exp[i] > top) top = exp[i];
	}
	gtrace_free(&T);
	int best = 1 << 30;
	for (int i = 0; i < NPALGS; i++) if (found[i] && cost[i] < best) best = cost[i];
	say(C_TEXT, "Every path search on the %d×%d %s grid", g_grid.w, g_grid.h, GRID_NAMES[g_grid.kind]);
	LINES L = {0};
	SB b = {0};
	sb_printf(&b, "    %s%-26s %6s %6s %9s  %s", fg(C_DIM), "algorithm", "moves", "cost", "expanded", "expanded");
	lines_take(&L, &b);
	for (int i = 0; i < NPALGS; i++) {
		if (found[i])
			sb_printf(&b, "    %s%-26s %s%6d %s%6d %s%9d  ", fg(C_TEXT), PALGS[i].name, fg(C_MUTED), moves[i],
			          fg(cost[i] == best ? C_OK : C_MUTED), cost[i], fg(C_MUTED), exp[i]);
		else
			sb_printf(&b, "    %s%-26s %s     —      — %9d  ", fg(C_TEXT), PALGS[i].name, fg(C_MUTED), exp[i]);
		bar(&b, exp[i], top, 24, C_ACCENT);
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
	say_more("Green cost is the cheapest path. Mud cells cost %d, others 1.", MUD_COST);
}

static void cmd_compare(int argc, char ** argv) {
	int t;
	if (argc < 1 || !strcmp(argv[0], "all")) compare_all();
	else if (!strcmp(argv[0], "path") || !strcmp(argv[0], "paths") || !strcmp(argv[0], "grid")) compare_paths();
	else if (parse_int(argv[0], &t)) compare_target(t);
	else say(C_ERR, "Usage: `/compare` (all targets), `/compare 42` or `/compare path`.");
}

static void pseudo_block(const char * const * pseudo) {
	LINES L = {0};
	SB b = {0};
	for (int i = 0; i < 9 && pseudo[i]; i++) {
		sb_printf(&b, "       %s%s", fg(C_CODE), pseudo[i]);
		lines_take(&L, &b);
	}
	say_raw(&L);
	lines_free(&L);
	sb_free(&b);
}

static void cmd_explain(int argc, char ** argv) {
	int a = argc ? find_salg(argv[0]) : g_alg, p = argc ? find_palg(argv[0]) : -1;
	if (a >= 0) {
		const SALG * s = &SALGS[a];
		say(C_TEXT, "**%s.** %s", s->name, s->summary);
		say_more("Best %s · average %s · worst %s · extra space O(1) · %s", s->best, s->avg, s->worst,
		         s->needs_sorted ? "needs sorted data" : "works on any data");
		pseudo_block(s->pseudo);
		say_more("%s Watch it with `/step %s`.", s->hint, s->key);
	} else if (p >= 0) {
		const PALG * s = &PALGS[p];
		say(C_TEXT, "**%s.** %s", s->name, s->summary);
		say_more("Time %s · path it finds: %s", s->complexity, strcmp(s->optimal, "no") ? s->optimal : "any, not the shortest");
		pseudo_block(s->pseudo);
		say_more("%s Watch it with `/step %s`.", s->hint, s->key);
	} else {
		say(C_ERR, "I don't know `%s`. `/algos` lists the algorithms.", argv[0]);
	}
}

static void cmd_data(int argc, char ** argv) {
	int fit = arr_fit(g_cols), v, kind = g_arr.kind == D_CUSTOM ? D_SORTED : g_arr.kind, n = 0;
	if (argc == 0) {
		say(C_TEXT, "The array: %d %s values (%s).", g_arr.n, data_label(),
		    g_arr.kind == D_CUSTOM ? (arr_sorted(&g_arr) ? "sorted" : "not sorted") : DATA_DESC[g_arr.kind]);
		show_array();
		return;
	}
	bool all_ints = true;
	for (int i = 0; i < argc; i++) if (!parse_int(argv[i], &v)) all_ints = false;
	if (all_ints && argc >= 2) {						/* your own values */
		ARRAY A = { {0}, 0, D_CUSTOM };
		for (int i = 0; i < argc && A.n < MAX_N; i++) parse_int(argv[i], &A.a[A.n++]);
		int maxn = (g_cols - 4) / arr_cell_width(&A);
		if (A.n > maxn) A.n = maxn > 1 ? maxn : 1;
		g_arr = A;
		say(C_OK, "Loaded %d values of your own, %s.", g_arr.n, arr_sorted(&g_arr) ? "sorted" : "not sorted");
		show_array();
		if (argc > g_arr.n) say_more("Kept the first %d of your %d values: %s.", g_arr.n, argc,
		                             g_arr.n == MAX_N ? "the array holds no more" : "no more fit the window");
		if (!arr_sorted(&g_arr)) say_more("Only linear search works on unsorted data. `/sort` sorts it.");
		return;
	}
	for (int i = 0; i < argc; i++) {
		int k;
		if (parse_int(argv[i], &v)) n = v;
		else if ((k = find_name(argv[i], DATA_NAMES, D_KINDS - 1)) >= 0) kind = k;
		else if (is_number(argv[i])) {
			say(C_ERR, "`%s` is out of range: numbers go from -9999 to 9999.", argv[i]);
			return;
		} else {
			say(C_ERR, "Unknown data kind `%s`. Try sorted, uniform, skewed, dups or random.", argv[i]);
			return;
		}
	}
	if (n <= 0) n = g_arr.n > 0 && g_arr.n <= fit ? g_arr.n : (fit < 24 ? fit : 24);
	bool trimmed = n > fit;
	if (n > fit) n = fit;
	if (n < 4) n = 4;
	arr_generate(&g_arr, kind, n);
	say(C_OK, "Generated %d %s values: %s.", g_arr.n, DATA_NAMES[g_arr.kind], DATA_DESC[g_arr.kind]);
	show_array();
	if (trimmed) say_more("Trimmed to %d values to fit the window.", n);
	if (!arr_sorted(&g_arr)) say_more("Only linear search works on unsorted data. `/sort` sorts it.");
}

static void cmd_sort(int argc, char ** argv) {
	(void)argc; (void)argv;
	arr_sort(&g_arr);
	if (g_arr.kind == D_RANDOM) g_arr.kind = D_SORTED;
	say(C_OK, "Sorted the %d values. Every algorithm can run on it now.", g_arr.n);
	show_array();
}

static void cmd_grid(int argc, char ** argv) {
	int w, h, kind = g_grid.kind, k;
	grid_fit(&w, &h);
	if (argc == 0) {
		say(C_TEXT, "The grid: %d×%d %s, %s. %d open cells.", g_grid.w, g_grid.h, GRID_NAMES[g_grid.kind],
		    GRID_DESC[g_grid.kind], grid_open_cells(&g_grid));
		show_grid();
		return;
	}
	for (int i = 0; i < argc; i++) {
		int a, b;
		char x;
		if (sscanf(argv[i], "%d%c%d", &a, &x, &b) == 3 && (x == 'x' || x == 'X')) {
			if (a < w) w = a;
			if (b < h) h = b;
		} else if ((k = find_name(argv[i], GRID_NAMES, G_KINDS)) >= 0) kind = k;
		else {
			say(C_ERR, "Unknown grid `%s`. Try maze, open, mud or empty, and optionally a size like 30x12.", argv[i]);
			return;
		}
	}
	grid_generate(&g_grid, kind, w, h);
	say(C_OK, "Made a %d×%d %s grid: %s.", g_grid.w, g_grid.h, GRID_NAMES[kind], GRID_DESC[kind]);
	show_grid();
}

static void cmd_path(int argc, char ** argv) {
	int p = g_palg;
	if (argc && (p = find_palg(argv[0])) < 0) {
		say(C_ERR, "I don't know the path search `%s`. Try bfs, dfs, dijkstra, astar or greedy.", argv[0]);
		return;
	}
	run_path(p, false);
}

static void cmd_speed(int argc, char ** argv) {
	int v;
	if (argc == 0) { say(C_TEXT, "Each step shows for **%d ms**. `/speed 100` is quicker, `+`/`-` change it while playing.", g_speed); return; }
	if (!parse_int(argv[0], &v) || v < 10 || v > 5000) { say(C_ERR, "Speed is milliseconds per step, 10 to 5000."); return; }
	g_speed = v;
	say(C_OK, "Each step now shows for **%d ms**.", v);
}

static void swatch(SB * b, int width) {
	for (int i = 0; i < width; i++) sb_printf(b, "%s█", fg(shade(i, width - 1)));
	sb_puts(b, RST);
}

static void grad_announce(void) {
	SB b = {0};
	swatch(&b, 24);
	say(C_OK, "Gradient is now **%s**%s %s", g_grad_name, g_grad_rev ? " (reversed)" : "", sb_str(&b));
	sb_free(&b);
}

/* /gradient: list, preset [reverse], reverse, or custom color stops */
static void cmd_gradient(int argc, char ** argv) {
	if (argc == 0) {
		say(C_TEXT, "Gradients color the bars and the visited cells. Current: **%s**%s, %s color.",
		    g_grad_name, g_grad_rev ? " (reversed)" : "", g_truecolor ? "24-bit" : "256");
		char keep_name[32];
		unsigned keep_rgb[GRAD_STOPS];
		int keep_n = g_grad_n;
		bool keep_rev = g_grad_rev;
		memcpy(keep_name, g_grad_name, sizeof keep_name);
		memcpy(keep_rgb, g_grad_rgb, sizeof keep_rgb);
		LINES L = {0};
		SB b = {0};
		for (int i = 0; i < NGPRESETS; i++) {
			grad_use_preset(i);
			bool cur = !strcmp(keep_name, GPRESETS[i].name);
			sb_printf(&b, "    %s%-10s ", fg(cur ? C_OK : C_CODE), GPRESETS[i].name);
			swatch(&b, 24);
			sb_printf(&b, "  %s%s", fg(C_DIM), GPRESETS[i].desc);
			lines_take(&L, &b);
		}
		memcpy(g_grad_name, keep_name, sizeof keep_name);
		memcpy(g_grad_rgb, keep_rgb, sizeof keep_rgb);
		g_grad_n = keep_n;
		g_grad_rev = keep_rev;
		grad_build();
		say_raw(&L);
		lines_free(&L);
		sb_free(&b);
		say_more("`/gradient magma`, `/gradient viridis reverse`, `/gradient reverse`, or your own stops: `/gradient #1e3a8a #f59e0b #fef3c7` (hex or xterm 0-255).");
		return;
	}
	if (argc == 1 && !strcmp(argv[0], "reverse")) {
		g_grad_rev = !g_grad_rev;
		grad_build();
		grad_announce();
		return;
	}
	int p = grad_find(argv[0]);
	if (p >= 0) {
		if (argc > 2 || (argc == 2 && strcmp(argv[1], "reverse"))) {
			say(C_ERR, "Usage: `/gradient %s` or `/gradient %s reverse`.", GPRESETS[p].name, GPRESETS[p].name);
			return;
		}
		grad_use_preset(p);
		if (argc == 2) { g_grad_rev = true; grad_build(); }
		grad_announce();
		return;
	}
	unsigned rgb[GRAD_STOPS];
	int n = 0;
	for (int i = 0; i < argc; i++) {
		if (n == GRAD_STOPS) { say(C_ERR, "A gradient takes at most %d colors.", GRAD_STOPS); return; }
		if (!grad_parse_color(argv[i], &rgb[n++])) {
			say(C_ERR, "`%s` is not a preset or a color. Use a preset name (`/gradient` lists them), hex like `#ff8800`, or an xterm color 0-255.", argv[i]);
			return;
		}
	}
	if (n < 2) {
		say(C_ERR, "A custom gradient needs at least two colors, e.g. `/gradient #000080 #ffd700`.");
		return;
	}
	memcpy(g_grad_rgb, rgb, sizeof rgb);
	g_grad_n = n;
	g_grad_rev = false;
	snprintf(g_grad_name, sizeof g_grad_name, "custom");
	grad_build();
	grad_announce();
}

/* /color: 24-bit or 256 colors */
static void cmd_color(int argc, char ** argv) {
	if (argc && (!strcmp(argv[0], "truecolor") || !strcmp(argv[0], "24bit") || !strcmp(argv[0], "256"))) {
		g_truecolor = strcmp(argv[0], "256") != 0;
		grad_build();
		SB b = {0};
		swatch(&b, 24);
		say(C_OK, "Using %s color %s", g_truecolor ? "24-bit" : "256", sb_str(&b));
		sb_free(&b);
		if (g_truecolor) say_more("If the swatch looks wrong, your terminal lacks 24-bit color: `/color 256` switches back.");
	} else if (argc) {
		say(C_ERR, "Usage: `/color truecolor` or `/color 256`.");
	} else {
		say(C_TEXT, "Gradients use **%s** color. `/color truecolor` gives smooth 24-bit gradients on terminals that support it; `/color 256` works everywhere.",
		    g_truecolor ? "24-bit" : "256");
	}
}

static void cmd_seed(int argc, char ** argv) {
	unsigned long seed;
	if (argc < 1 || !parse_seed(argv[0], &seed)) { say(C_ERR, "Usage: `/seed 42` (0 to 2147483647)."); return; }
	rng_seed(seed);
	say(C_OK, "Seed set to %lu. The next `/data`, `/grid` and random targets are reproducible.", seed);
}

static void cmd_pet(int argc, char ** argv) {
	if (argc && (!strcmp(argv[0], "on") || !strcmp(argv[0], "off"))) {
		g_pet_on = !strcmp(argv[0], "on");
		say(C_OK, g_pet_on ? "Hoot is back above the prompt." : "Hoot is hidden. `/pet on` brings it back.");
		if (g_pet_on) pet_say("hoo!", 3000);
	} else if (argc) {
		say(C_ERR, "Usage: `/pet on` or `/pet off`.");
	} else {
		say(C_TEXT, "Hoot is a pink pixel owl that sits above the prompt: it watches searches, cheers a hit, frowns at a miss and falls asleep after a minute without keys. It is %s%s.",
		    g_pet_on ? "on" : "off",
		    g_pet_on && !pet_fits() ? ", but hidden because the window is smaller than 60×22" : "");
	}
}

static void cmd_clear(int argc, char ** argv) {
	(void)argc; (void)argv;
	ui_clear();
	block_add(B_BANNER, 0, NULL, NULL);
}

static void cmd_exit(int argc, char ** argv) {
	(void)argc; (void)argv;
	g_quit = true;
}

/*---- PLAIN-LANGUAGE REQUESTS -------------*/
/* words that say nothing about a request, looked up before abbreviations */
static const char * FILLER =
	" a about again algorithm algorithms all an and any are array at be by can could data do does element elements find"
	" for from get give go has have i in into is it item items its just let like list look make me my need now number"
	" numbers of on one or our please run search searches searching see set should show some target that the them then"
	" there these this to try up use using value values want watch we will with would you your ";

typedef struct { char w[48]; bool comma; } ASKWORD;

/* one word of a request: lower case, no quotes, brackets, punctuation or 's */
static ASKWORD word_of(const char * s) {
	ASKWORD o = { "", false };
	lower(o.w, s + strspn(s, "(\"'"), sizeof o.w);
	size_t n = strlen(o.w);
	while (n && strchr(",.?!:;)\"'", o.w[n - 1])) { o.comma = o.comma || o.w[n - 1] == ','; o.w[--n] = 0; }
	if (n > 2 && !strcmp(o.w + n - 2, "'s")) o.w[n - 2] = 0;
	return o;
}

/* exact key or alias of an array search (sets *ai) or a path search (sets *pi) */
static bool named(const char * w, int * ai, int * pi) {
	for (int i = 0; i < NSALGS; i++)
		if (!strcmp(w, SALGS[i].key) || word_in(SALGS[i].aliases, w)) { *ai = i; return true; }
	for (int i = 0; i < NPALGS; i++)
		if (!strcmp(w, PALGS[i].key) || word_in(PALGS[i].aliases, w)) { *pi = i; return true; }
	return false;
}

/* A search spelled in several words: in "breadth first search", "first" does not
   mean leftmost. Joins up to 3 words from w on into a key or alias, skipping
   "search"; returns how many words that took, 0 for none. */
static int long_name(const ASKWORD * w, int n, int * ai, int * pi) {
	char all[150] = "";
	int used = 0, parts = 0;
	for (int i = 0; i < n && parts < 3; i++) {
		if (strcmp(w[i].w, "search")) {
			char * e = all + strlen(all);
			for (const char * c = w[i].w; *c; c++) if (*c != '-') *e++ = *c;
			*e = 0;
			if (++parts > 1 && named(all, ai, pi)) used = i + 1;
		}
		if (w[i].comma) break;
	}
	return used;
}

static void natural(int argc, char ** argv) {
	static ASKWORD ws[MAX_ARGS];
	enum { OTHER, ALGO, KIND };
	int n = 0, ai = -1, pi = -1, t = 0, count = 0, gk = -1, dk = -1, last = OTHER;
	bool has_t = false, sized = false, compare = false, explain = false, path = false, help = false, quit = false, sort = false;
	for (int i = 0; i < argc; i++) { ws[n] = word_of(argv[i]); if (ws[n].w[0]) n++; }
	for (int i = 0; i < n; i++) {
		const char * w = ws[i].w, * next = i + 1 < n ? ws[i + 1].w : "";
		int v, k, used = long_name(ws + i, n - i, &ai, &pi), was = last;
		last = OTHER;
		if (used) { i += used - 1; last = ALGO; }
		else if (parse_int(w, &v)) {			/* "skewed 30" and "30 values" say how many, "binary 42" and "find 42" what to find */
			if (was == KIND || (was != ALGO && (word_in(" values numbers elements items ", next) || name_index(next, DATA_NAMES, D_KINDS - 1) >= 0))) {
				count = v; sized = true;
			} else { t = v; has_t = true; }
		}
		else if (word_in(" compare vs race ", w)) compare = true;
		else if (word_in(" explain how what why describe ", w)) explain = true;
		else if (word_in(" help commands ", w)) help = true;
		else if (word_in(" exit quit bye ", w)) quit = true;
		else if (word_in(" path paths grid pathfinding ", w)) path = true;
		else if (!strcmp(w, "sort")) sort = true;
		else if (!strcmp(w, "random") && word_in(" target value number element item ", next)) continue;	/* any target will do */
		else if ((k = name_index(w, DATA_NAMES, D_KINDS - 1)) >= 0) { dk = k; last = KIND; }
		else if ((k = name_index(w, GRID_NAMES, G_KINDS)) >= 0) gk = k;
		else if (named(w, &ai, &pi)) last = ALGO;
		else if (word_in(FILLER, w)) last = !strcmp(w, "of") ? KIND : word_in(" algorithm array data list search ", w) ? was : OTHER;
		else if ((k = find_salg(w)) >= 0) { ai = k; last = ALGO; }				/* abbreviations from here on */
		else if ((k = find_palg(w)) >= 0) { pi = k; last = ALGO; }
		else if (strlen(w) >= 3 && (k = find_name(w, GRID_NAMES, G_KINDS)) >= 0) gk = k;
		else if (strlen(w) >= 4 && (k = find_name(w, DATA_NAMES, D_KINDS - 1)) >= 0) { dk = k; last = KIND; }
	}
	if (quit) { g_quit = true; return; }
	if (n == 1 || n == 2) {
		for (int i = 0; i < NGPRESETS; i++)
			if (!strcmp(ws[0].w, GPRESETS[i].name)) { char * gv[2] = { ws[0].w, ws[1].w }; cmd_gradient(n, gv); return; }
	}
	if (help) { cmd_help(0, NULL); return; }
	if (explain && !compare && (ai >= 0 || pi >= 0)) {
		char * a[1] = { (char *)(ai >= 0 ? SALGS[ai].key : PALGS[pi].key) };
		cmd_explain(1, a);
		return;
	}

	/* the array or the grid first, then whatever runs on it */
	bool grid = gk >= 0 || pi >= 0 || (path && ai < 0), runs = ai >= 0 || has_t || compare || sort, changed = false;
	if (!grid && (sized || (dk >= 0 && !(runs && dk == g_arr.kind)))) {	/* an array of that kind can stay */
		char nb[16], * dv[2];
		int dn = 0;
		if (dk >= 0) dv[dn++] = (char *)DATA_NAMES[dk];
		if (sized) { snprintf(nb, sizeof nb, "%d", count); dv[dn++] = nb; }
		cmd_data(dn, dv);
		changed = true;
	}
	if (!grid && sort) { cmd_sort(0, NULL); changed = true; }
	if (gk >= 0) {
		int w, h;
		grid_fit(&w, &h);
		grid_generate(&g_grid, gk, w, h);
		say(C_OK, "Made a %d×%d %s grid.", g_grid.w, g_grid.h, GRID_NAMES[gk]);
	}

	if (compare) {
		if (path || grid) compare_paths();
		else if (has_t) compare_target(t);
		else compare_all();
	}
	else if (grid) run_path(pi >= 0 ? pi : g_palg, false);
	else if (ai >= 0 || has_t) run_array(ai >= 0 ? ai : g_alg, has_t, t, false);
	else if (!changed) say(C_TEXT, "I only speak search. Try `binary 42`, `astar on a maze`, `compare all`, `explain jump` or `/help`.");
}

/*---- DISPATCH ----------------------------*/
static void execute(const char * line) {
	char buf[INPUT_MAX + 1], * argv[MAX_ARGS];
	int argc = 0;
	snprintf(buf, sizeof buf, "%s", line);
	for (char * tok = strtok(buf, " \t"); tok && argc < MAX_ARGS; tok = strtok(NULL, " \t")) argv[argc++] = tok;
	if (!argc) return;
	if (argv[0][0] != '/') { natural(argc, argv); return; }
	char name[48];
	lower(name, argv[0], sizeof name);
	if (!strcmp(name, "/quit") || !strcmp(name, "/q")) { g_quit = true; return; }
	if (!strcmp(name, "/show")) { cmd_data(0, NULL); return; }
	if (!strcmp(name, "/theme")) { cmd_gradient(argc - 1, argv + 1); return; }
	if (!strcmp(name, "/?")) { cmd_help(0, NULL); return; }
	for (int i = 0; i < NCMDS; i++)
		if (!strcmp(name, CMDS[i].name)) { CMDS[i].fn(argc - 1, argv + 1); return; }
	int hit = -1, hits = 0;				/* unique prefix: /exp → /explain */
	for (int i = 0; i < NCMDS; i++) if (has_prefix(CMDS[i].name, name)) { hit = i; hits++; }
	if (hits == 1) { CMDS[hit].fn(argc - 1, argv + 1); return; }
	say(C_ERR, "Unknown command `%s`. Type `/help` for the list.", argv[0]);
}

/*---- AUTOCOMPLETE ------------------------*/
typedef struct { char name[40]; const char * desc; } SUG;
#define MAX_SUG		24

static void sug_add(SUG * s, int * n, const char * name, const char * desc, const char * part) {
	if (*n >= MAX_SUG || !has_prefix(name, part)) return;
	snprintf(s[*n].name, sizeof s[*n].name, "%s", name);
	s[*n].desc = desc;
	(*n)++;
}

/* suggestions for the text being typed; *from is where the completed word starts */
static int suggest(SUG * s, int * from) {
	int n = 0;
	if (g_len == 0 || g_in[0] != '/') return 0;
	char * sp = strchr(g_in, ' ');
	if (!sp) {
		*from = 0;
		for (int i = 0; i < NCMDS; i++) sug_add(s, &n, CMDS[i].name, CMDS[i].desc, g_in);
	} else {
		const char * part = sp + 1;
		if (strchr(part, ' ')) return 0;
		char name[48];
		size_t len = (size_t)(sp - g_in);
		if (len >= sizeof name) return 0;
		memcpy(name, g_in, len);
		name[len] = 0;
		int c = -1;
		for (int i = 0; i < NCMDS; i++) if (!strcmp(name, CMDS[i].name)) c = i;
		if (c < 0) return 0;
		*from = (int)(part - g_in);
		switch (CMDS[c].comp) {
		case COMP_ALGS:
			for (int i = 0; i < NSALGS; i++) sug_add(s, &n, SALGS[i].key, SALGS[i].name, part);
			for (int i = 0; i < NPALGS; i++) sug_add(s, &n, PALGS[i].key, PALGS[i].name, part);
			break;
		case COMP_PATHS:
			for (int i = 0; i < NPALGS; i++) sug_add(s, &n, PALGS[i].key, PALGS[i].name, part);
			break;
		case COMP_DATA:
			for (int i = 0; i < D_KINDS - 1; i++) sug_add(s, &n, DATA_NAMES[i], DATA_DESC[i], part);
			break;
		case COMP_GRID:
			for (int i = 0; i < G_KINDS; i++) sug_add(s, &n, GRID_NAMES[i], GRID_DESC[i], part);
			break;
		case COMP_THEME:
			for (int i = 0; i < NGPRESETS; i++) sug_add(s, &n, GPRESETS[i].name, GPRESETS[i].desc, part);
			sug_add(s, &n, "reverse", "flip the current gradient", part);
			break;
		case COMP_COLOR:
			sug_add(s, &n, "truecolor", "smooth 24-bit color", part);
			sug_add(s, &n, "256", "the 256-color palette, works everywhere", part);
			break;
		case COMP_ONOFF:
			sug_add(s, &n, "on", "show Hoot", part);
			sug_add(s, &n, "off", "hide Hoot", part);
			break;
		case COMP_COMPARE:
			sug_add(s, &n, "all", "average probes over every target", part);
			sug_add(s, &n, "path", "every path search on the grid", part);
			break;
		}
	}
	if (n == 1 && !strcmp(s[0].name, g_in + *from)) return 0;	/* already typed in full */
	return n;
}

/*---- IDLE PANEL: input box and what sits under it ----*/
static void idle_panel(LINES * out) {
	SB b = {0};
	int avail = g_cols - 1 - 4 - 2;			/* box borders and "> " */
	sb_printf(&b, "%s>" RST " ", fg(C_MUTED));
	if (g_len == 0) {
		const char * ph = "Try \"binary 42\", \"astar on a maze\" or /help";
		sb_printf(&b, INV "%c" RST "%s%s", ph[0], fg(C_FAINT), ph + 1);
	} else {
		int start = g_cur >= avail ? g_cur - avail + 1 : 0;
		for (int i = start; i <= g_len && i - start < avail; i++) {
			char ch = i < g_len ? g_in[i] : ' ';
			if (i == g_cur) sb_printf(&b, INV "%c" RST, ch);
			else sb_putc(&b, ch);
		}
	}
	if (pet_fits()) pet_strip(out, NULL);
	box_lines(out, sb_str(&b));
	sb_clear(&b);

	SUG s[MAX_SUG];
	int from = 0, n = suggest(s, &from);
	if (n > 0) {
		if (g_sel >= n) g_sel = n - 1;
		int shown = n < 7 ? n : 7, first = g_sel - shown / 2;
		if (first < 0) first = 0;
		if (first > n - shown) first = n - shown;
		for (int i = first; i < first + shown; i++) {
			bool on = i == g_sel;
			sb_printf(&b, "  %s%-16s %s%s", fg(on ? C_CODE : C_MUTED), s[i].name, fg(on ? C_CODE : C_DIM), s[i].desc);
			SB c = {0};
			sb_put_clip(&c, sb_str(&b), g_cols - 1);
			sb_puts(&c, RST);
			lines_add(out, sb_str(&c));
			sb_free(&c);
			sb_clear(&b);
		}
		if (n > shown) hint_line(out, "↑/↓ to choose · tab to complete · enter to run", NULL);
	} else if (g_show_help) {
		hint_line(out, "/ for commands          ↑/↓ for history       tab to complete", NULL);
		hint_line(out, "esc to clear input      ctrl+l to redraw      ctrl+c twice to exit", NULL);
		hint_line(out, "playback: space pause · ←/→ step · +/- speed · enter finish · esc stop", NULL);
	} else {
		char right[160];
		snprintf(right, sizeof right, "%s · %d %s · %s · %d ms/step", SALGS[g_alg].key, g_arr.n, data_label(),
		         PALGS[g_palg].key, g_speed);
		if (g_ctrlc_at) hint_line(out, "Press Ctrl-C again to exit", right);
		else hint_line(out, "? for shortcuts", right);
	}
	sb_free(&b);
}

static void banner_lines(LINES * out, int cols) {
	int w = cols - 1 < 58 ? cols - 1 : 58;
	SB b = {0};
	const char * rows[6];
	char info[96];
	snprintf(info, sizeof info, "%d array searches · %d path searches · v%s", NSALGS, NPALGS, APP_VERSION);
	rows[0] = NULL;
	rows[1] = "";
	rows[2] = "/help for help, /algos for the algorithm list";
	rows[3] = "";
	rows[4] = info;
	sb_printf(&b, "%s╭", fg(C_ACCENT));
	sb_rep(&b, "─", w - 2);
	sb_puts(&b, "╮" RST);
	lines_take(out, &b);
	for (int i = 0; i < 5; i++) {
		SB c = {0};
		if (i == 0) sb_printf(&c, "%s✻" RST " Welcome to " BOLD "Search-CLI" NOBOLD "!", fg(C_ACCENT));
		else sb_printf(&c, "  %s%s", fg(C_MUTED), rows[i]);
		sb_printf(&b, "%s│" RST " ", fg(C_ACCENT));
		int used = sb_put_clip(&b, sb_str(&c), w - 4);
		sb_puts(&b, RST);
		sb_pad(&b, w - 4 - used);
		sb_printf(&b, " %s│" RST, fg(C_ACCENT));
		lines_take(out, &b);
		sb_free(&c);
	}
	sb_printf(&b, "%s╰", fg(C_ACCENT));
	sb_rep(&b, "─", w - 2);
	sb_puts(&b, "╯" RST);
	lines_take(out, &b);
	sb_free(&b);
}

static void welcome(void) {
	block_add(B_BANNER, 0, NULL, NULL);
	block_add(B_BLANK, 0, NULL, NULL);
	say_text("%sTips for getting started:", fg(C_MUTED));
	block_add(B_BLANK, 0, NULL, NULL);
	say_text("1. Type `binary 42` or `/run` to watch a search");
	say_text("2. `/step jump` walks through one probe at a time with ←/→");
	say_text("3. `/compare` races every algorithm on the same data");
	say_text("4. `/grid mud` then `/path astar` for path finding");
}

/*---- LINE EDITOR -------------------------*/
static void input_set(const char * s) {
	snprintf(g_in, sizeof g_in, "%s", s);
	g_len = (int)strlen(g_in);
	g_cur = g_len;
	g_sel = 0;
}

static void history_add(const char * s) {
	if (g_nhist && !strcmp(g_hist[g_nhist - 1], s)) return;
	if (g_nhist == HIST_MAX) {
		free(g_hist[0]);
		memmove(g_hist, g_hist + 1, sizeof(char *) * (HIST_MAX - 1));
		g_nhist--;
	}
	g_hist[g_nhist++] = xstrdup(s);
}

static void submit(void) {
	char line[INPUT_MAX + 1];
	snprintf(line, sizeof line, "%s", g_in);
	input_set("");
	g_show_help = false;
	char * p = line;							/* trim */
	while (*p == ' ') p++;
	size_t n = strlen(p);
	while (n && p[n - 1] == ' ') p[--n] = 0;
	if (!n) { g_hpos = g_nhist; return; }
	history_add(p);
	g_hpos = g_nhist;
	say_user(p);
	execute(p);
}

/* apply the selected suggestion; true when there was one */
static bool complete(bool add_space) {
	SUG s[MAX_SUG];
	int from = 0, n = suggest(s, &from);
	if (n <= 0) return false;
	char buf[INPUT_MAX + 1];
	snprintf(buf, sizeof buf, "%.*s%s%s", from, g_in, s[g_sel < n ? g_sel : 0].name, add_space ? " " : "");
	input_set(buf);
	return true;
}

static void handle_key(int k) {
	SUG s[MAX_SUG];
	int from, nsug = suggest(s, &from);
	if (k != K_CTRL('c')) g_ctrlc_at = 0;
	if (k != '?') g_show_help = false;
	switch (k) {
	case K_ENTER: case '\n':
		if (nsug > 0) complete(false);
		submit();
		break;
	case K_TAB:
		complete(true);
		break;
	case K_UP:
		if (nsug > 0) { g_sel = (g_sel + nsug - 1) % nsug; break; }
		if (g_hpos > 0) {
			if (g_hpos == g_nhist) snprintf(g_hsave, sizeof g_hsave, "%s", g_in);
			input_set(g_hist[--g_hpos]);
		}
		break;
	case K_DOWN: case K_SHIFT_TAB:
		if (nsug > 0) { g_sel = (g_sel + 1) % nsug; break; }
		if (g_hpos < g_nhist) {
			g_hpos++;
			input_set(g_hpos == g_nhist ? g_hsave : g_hist[g_hpos]);
		}
		break;
	case K_LEFT:  if (g_cur > 0) g_cur--; break;
	case K_RIGHT: if (g_cur < g_len) g_cur++; break;
	case K_HOME: case K_CTRL('a'): g_cur = 0; break;
	case K_END:  case K_CTRL('e'): g_cur = g_len; break;
	case K_BACKSPACE: case 8:
		if (g_cur > 0) {
			memmove(g_in + g_cur - 1, g_in + g_cur, (size_t)(g_len - g_cur + 1));
			g_cur--; g_len--; g_sel = 0;
		}
		break;
	case K_DEL:
		if (g_cur < g_len) {
			memmove(g_in + g_cur, g_in + g_cur + 1, (size_t)(g_len - g_cur));
			g_len--; g_sel = 0;
		}
		break;
	case K_CTRL('u'):
		memmove(g_in, g_in + g_cur, (size_t)(g_len - g_cur + 1));
		g_len -= g_cur; g_cur = 0; g_sel = 0;
		break;
	case K_CTRL('k'):
		g_in[g_cur] = 0; g_len = g_cur; g_sel = 0;
		break;
	case K_CTRL('w'): {
		int i = g_cur;
		while (i > 0 && g_in[i - 1] == ' ') i--;
		while (i > 0 && g_in[i - 1] != ' ') i--;
		memmove(g_in + i, g_in + g_cur, (size_t)(g_len - g_cur + 1));
		g_len -= g_cur - i; g_cur = i; g_sel = 0;
		break;
	}
	case K_CTRL('l'):
		ui_repaint();
		break;
	case K_ESC:
		input_set("");
		break;
	case K_CTRL('c'):
		if (g_len) input_set("");
		else if (g_ctrlc_at && now_ms() - g_ctrlc_at < 2000) g_quit = true;
		else g_ctrlc_at = now_ms();
		break;
	case K_CTRL('d'):
		if (!g_len) g_quit = true;
		break;
	default:
		if (k == '?' && g_len == 0) { g_show_help = !g_show_help; break; }
		if (k >= 32 && k < 127 && g_len < INPUT_MAX) {
			memmove(g_in + g_cur + 1, g_in + g_cur, (size_t)(g_len - g_cur + 1));
			g_in[g_cur++] = (char)k;
			g_len++;
			g_sel = 0;
		}
	}
}

/*---- MAIN LOOP ---------------------------*/
static void app_setup(void) {
	term_size(&g_cols, &g_rows);
	if (!g_grad_n) grad_init();
	int w, h;
	arr_generate(&g_arr, D_SORTED, arr_fit(g_cols) < 24 ? arr_fit(g_cols) : 24);
	grid_fit(&w, &h);
	grid_generate(&g_grid, G_MAZE, w, h);
}

static void repl(void) {
	welcome();
	if (!g_interactive) {						/* piped input: one request per line */
		char line[INPUT_MAX + 2];
		ui_flush();
		while (!g_quit && fgets(line, sizeof line, stdin)) {
			line[strcspn(line, "\r\n")] = 0;
			input_set(line);
			submit();
			ui_flush();
		}
		return;
	}
	g_pet_last_key = now_ms();
	pet_say("hoo!", 3000);
	bool redraw = true;
	while (!g_quit && !g_eof) {
		ui_check_resize();
		if (redraw) { ui_flush(); pet_dirty(); }
		int k = term_key(pet_fits() ? 200 : g_ctrlc_at ? 250 : 1000);
		if (k == K_TIMEOUT) {
			redraw = pet_dirty();
			if (g_ctrlc_at && now_ms() - g_ctrlc_at > 2000) { g_ctrlc_at = 0; redraw = true; }
			continue;
		}
		if (k == K_EOF) break;
		pet_wake();
		handle_key(k);
		redraw = true;
	}
	SB o = {0};									/* leave the transcript, drop the live region */
	dyn_erase(&o);
	term_write(sb_str(&o), o.len);
	sb_free(&o);
}

#endif
