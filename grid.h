/*
 *	GRID.H
 *	------
 *	Grids (maze, open field, mud, empty) and path search on them:
 *	BFS, DFS, Dijkstra, A* and greedy best-first. Each search records
 *	events (frontier, visit, path) grouped into steps for playback.
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_GRID_H
#define SEARCHCLI_GRID_H

#define GW		64
#define GH		32
#define MUD_COST	5

enum { CELL_EMPTY, CELL_WALL, CELL_MUD };
enum { G_MAZE, G_OPEN, G_MUD, G_EMPTY, G_KINDS };
static const char * GRID_NAMES[G_KINDS] = { "maze", "open", "mud", "empty" };
static const char * GRID_DESC[G_KINDS] = {
	"corridors with a few loops",
	"scattered walls",
	"walls plus mud patches that cost 5 to cross",
	"no walls at all",
};

typedef struct {
	int w, h, kind;
	unsigned char c[GH][GW];
	int sx, sy, gx, gy;
} GRID;

static const int DX[4] = { 0, 1, 0, -1 };	/* up, right, down, left */
static const int DY[4] = { -1, 0, 1, 0 };

static bool cell_open(const GRID * g, int x, int y) {
	return x >= 0 && y >= 0 && x < g->w && y < g->h && g->c[y][x] != CELL_WALL;
}

static int cell_cost(const GRID * g, int x, int y) { return g->c[y][x] == CELL_MUD ? MUD_COST : 1; }

static int grid_open_cells(const GRID * g) {
	int n = 0;
	for (int y = 0; y < g->h; y++)
		for (int x = 0; x < g->w; x++)
			n += g->c[y][x] != CELL_WALL;
	return n;
}

static bool grid_reachable(const GRID * g) {
	static int q[GW * GH];
	static unsigned char seen[GH][GW];
	memset(seen, 0, sizeof seen);
	int head = 0, tail = 0;
	q[tail++] = g->sy * GW + g->sx;
	seen[g->sy][g->sx] = 1;
	while (head < tail) {
		int x = q[head] % GW, y = q[head] / GW;
		head++;
		if (x == g->gx && y == g->gy) return true;
		for (int d = 0; d < 4; d++) {
			int nx = x + DX[d], ny = y + DY[d];
			if (cell_open(g, nx, ny) && !seen[ny][nx]) {
				seen[ny][nx] = 1;
				q[tail++] = ny * GW + nx;
			}
		}
	}
	return false;
}

static void grid_fill(GRID * g, int v) {
	for (int y = 0; y < g->h; y++)
		for (int x = 0; x < g->w; x++)
			g->c[y][x] = (unsigned char)v;
}

static void grid_maze(GRID * g) {
	static int stack[GW * GH];
	grid_fill(g, CELL_WALL);
	int top = 0;
	g->c[1][1] = CELL_EMPTY;
	stack[top++] = 1 * GW + 1;
	while (top) {						/* recursive backtracker on odd cells */
		int x = stack[top - 1] % GW, y = stack[top - 1] / GW;
		int dirs[4], nd = 0;
		for (int d = 0; d < 4; d++) {
			int nx = x + 2 * DX[d], ny = y + 2 * DY[d];
			if (nx > 0 && ny > 0 && nx < g->w - 1 && ny < g->h - 1 && g->c[ny][nx] == CELL_WALL)
				dirs[nd++] = d;
		}
		if (!nd) { top--; continue; }
		int d = dirs[rng_int(nd)];
		g->c[y + DY[d]][x + DX[d]] = CELL_EMPTY;
		g->c[y + 2 * DY[d]][x + 2 * DX[d]] = CELL_EMPTY;
		stack[top++] = (y + 2 * DY[d]) * GW + x + 2 * DX[d];
	}
	int extra = g->w * g->h / 24;		/* knock out walls so there are loops */
	for (int k = 0, tries = 0; k < extra && tries < 5000; tries++) {
		int x = 1 + rng_int(g->w - 2), y = 1 + rng_int(g->h - 2);
		if (g->c[y][x] != CELL_WALL) continue;
		bool horiz = g->c[y][x - 1] != CELL_WALL && g->c[y][x + 1] != CELL_WALL
		          && g->c[y - 1][x] == CELL_WALL && g->c[y + 1][x] == CELL_WALL;
		bool vert  = g->c[y - 1][x] != CELL_WALL && g->c[y + 1][x] != CELL_WALL
		          && g->c[y][x - 1] == CELL_WALL && g->c[y][x + 1] == CELL_WALL;
		if (horiz || vert) { g->c[y][x] = CELL_EMPTY; k++; }
	}
	g->sx = 1; g->sy = 1;
	g->gx = g->w - 2; g->gy = g->h - 2;
}

static void grid_scatter(GRID * g, int wall_pct, int mud_blobs) {
	grid_fill(g, CELL_EMPTY);
	for (int y = 0; y < g->h; y++)
		for (int x = 0; x < g->w; x++)
			if (rng_int(100) < wall_pct) g->c[y][x] = CELL_WALL;
	for (int b = 0; b < mud_blobs; b++) {
		int cx = rng_int(g->w), cy = rng_int(g->h), r = 1 + rng_int(2);
		for (int y = cy - r; y <= cy + r; y++)
			for (int x = cx - r * 2; x <= cx + r * 2; x++)	/* cells are 2 columns wide, keep blobs round */
				if (x >= 0 && y >= 0 && x < g->w && y < g->h && g->c[y][x] == CELL_EMPTY
				    && (x - cx) * (x - cx) + 4 * (y - cy) * (y - cy) <= 4 * r * r + 2)
					g->c[y][x] = CELL_MUD;
	}
	g->sx = 1; g->sy = g->h / 2;
	g->gx = g->w - 2; g->gy = g->h / 2;
	g->c[g->sy][g->sx] = CELL_EMPTY;
	g->c[g->gy][g->gx] = CELL_EMPTY;
}

/* sizes are clamped; mazes need odd sides */
static void grid_generate(GRID * g, int kind, int w, int h) {
	if (w > GW) w = GW;
	if (h > GH) h = GH;
	if (w < 7) w = 7;
	if (h < 5) h = 5;
	if (kind == G_MAZE) {
		if (!(w & 1)) w--;
		if (!(h & 1)) h--;
	}
	g->w = w; g->h = h; g->kind = kind;
	for (int tries = 0; tries < 60; tries++) {
		switch (kind) {
			case G_MAZE:  grid_maze(g); break;
			case G_OPEN:  grid_scatter(g, 27, 0); break;
			case G_MUD:   grid_scatter(g, 12, w * h / 110 + 2); break;
			default:      grid_scatter(g, 0, 0);
		}
		if (grid_reachable(g)) return;
	}
}

/*---- SEARCH TRACE ------------------------*/
enum { GE_FRONTIER = 1, GE_VISIT, GE_PATH };

typedef struct { unsigned char type, x, y; } GEV;

typedef struct {
	int ev_end;				/* events [0, ev_end) are applied in this step */
	int cx, cy;				/* cell expanded in this step, -1 when none */
	int expanded, frontier;
	int done;				/* 0 running, 1 found, 2 no path */
	char msg[160];
} GSTEP;

typedef struct {
	GEV * ev;   int nev, cev;
	GSTEP * st; int nst, cst;
	bool found;
	int moves, cost, expanded;
} GTRACE;

static void gtrace_free(GTRACE * t) {
	free(t->ev);
	free(t->st);
	memset(t, 0, sizeof *t);
}

static void gev(GTRACE * t, int type, int x, int y) {
	if (t->nev == t->cev) {
		t->cev = t->cev ? t->cev * 2 : 256;
		t->ev = xrealloc(t->ev, sizeof(GEV) * (size_t)t->cev);
	}
	t->ev[t->nev++] = (GEV){ (unsigned char)type, (unsigned char)x, (unsigned char)y };
}

static void gstep(GTRACE * t, int cx, int cy, int expanded, int frontier, int done, const char * fmt, ...) {
	if (t->nst == t->cst) {
		t->cst = t->cst ? t->cst * 2 : 128;
		t->st = xrealloc(t->st, sizeof(GSTEP) * (size_t)t->cst);
	}
	GSTEP * s = &t->st[t->nst++];
	s->ev_end = t->nev;
	s->cx = cx; s->cy = cy;
	s->expanded = expanded;
	s->frontier = frontier;
	s->done = done;
	va_list ap;
	va_start(ap, fmt);
	vsnprintf(s->msg, sizeof s->msg, fmt, ap);
	va_end(ap);
}

/*---- FRONTIER: queue, stack or binary heap ----*/
typedef struct { int pri, h, seq, node, parent, g; } PQE;

typedef struct { PQE * v; int n, head, cap; int mode; } FRONT;	/* mode: 0 FIFO, 1 LIFO, 2 heap */

static bool pqe_less(const PQE * a, const PQE * b) {
	if (a->pri != b->pri) return a->pri < b->pri;
	if (a->h != b->h) return a->h < b->h;		/* prefer cells nearer the goal on ties */
	return a->seq < b->seq;
}

static void front_push(FRONT * f, PQE e) {
	if (f->n == f->cap) {
		f->cap = f->cap ? f->cap * 2 : 256;
		f->v = xrealloc(f->v, sizeof(PQE) * (size_t)f->cap);
	}
	int i = f->n++;
	if (f->mode != 2) { f->v[i] = e; return; }
	while (i > 0) {
		int p = (i - 1) / 2;
		if (!pqe_less(&e, &f->v[p])) break;
		f->v[i] = f->v[p];
		i = p;
	}
	f->v[i] = e;
}

static bool front_empty(const FRONT * f) { return f->head >= f->n; }

static PQE front_pop(FRONT * f) {
	if (f->mode == 0) return f->v[f->head++];
	if (f->mode == 1) return f->v[--f->n];
	PQE top = f->v[0], last = f->v[--f->n];
	int i = 0;
	while (1) {
		int l = 2 * i + 1, r = l + 1, m = i;
		const PQE * best = &last;
		if (l < f->n && pqe_less(&f->v[l], best)) { m = l; best = &f->v[l]; }
		if (r < f->n && pqe_less(&f->v[r], best)) { m = r; }
		if (m == i) break;
		f->v[i] = f->v[m];
		i = m;
	}
	if (f->n) f->v[i] = last;
	return top;
}

/*---- PATH ALGORITHMS ---------------------*/
enum { P_BFS, P_DFS, P_DIJKSTRA, P_ASTAR, P_GREEDY };

typedef struct {
	const char * key;
	const char * aliases;
	const char * name;
	int id;
	const char * optimal;
	const char * complexity;
	const char * verb;
	const char * summary;
	const char * hint;
	const char * pseudo[9];
} PALG;

static const PALG PALGS[] = {
	{ "bfs", " breadth breadth-first breadthfirst ", "Breadth-first search", P_BFS, "fewest moves",
	  "O(V + E)", "Flooding",
	  "Explores in rings of equal step count from the start using a FIFO queue. Finds the path with the fewest moves but ignores what the cells cost.",
	  "On `/grid mud` it walks straight through mud; Dijkstra and A* go around.",
	  { "queue ← [S], seen ← {S}", "while queue not empty:", "    c ← pop front", "    if c = G: return path",
	    "    for each open neighbour m of c:", "        if m not seen: seen ← seen + m, parent[m] ← c, push m" } },
	{ "dfs", " depth depth-first depthfirst ", "Depth-first search", P_DFS, "no",
	  "O(V + E)", "Diving",
	  "Follows one corridor as deep as it can with a LIFO stack before backtracking. Finds a path, rarely the shortest.",
	  "Compare its path length with `/path bfs` on the same grid.",
	  { "stack ← [S]", "while stack not empty:", "    c ← pop top", "    if c visited: continue", "    mark c visited",
	    "    if c = G: return path", "    push every unvisited open neighbour of c" } },
	{ "dijkstra", " dij uniform ucs uniform-cost uniformcost ", "Dijkstra's algorithm", P_DIJKSTRA, "cheapest",
	  "O((V + E) log V)", "Relaxing",
	  "Always expands the cell with the lowest cost from the start, so it finds the cheapest path, walking around mud when that is cheaper.",
	  "It expands in every direction; A* finds the same cost with fewer expansions.",
	  { "g[S] ← 0, heap ← [(0, S)]", "while heap not empty:", "    c ← pop lowest g", "    if c = G: return path",
	    "    for each open neighbour m of c:", "        if g[c] + cost(m) < g[m]:", "            g[m] ← g[c] + cost(m), push (g[m], m)" } },
	{ "astar", " a* a-star a_star star ", "A* search", P_ASTAR, "cheapest",
	  "O((V + E) log V)", "Estimating",
	  "Dijkstra plus a guess of the cost still to go (Manhattan distance to the goal). The guess never overestimates, so the path is still the cheapest, with far fewer cells expanded.",
	  "f = g + h: cost so far plus Manhattan distance to the goal.",
	  { "g[S] ← 0, heap ← [(h(S), S)]", "while heap not empty:", "    c ← pop lowest f = g + h", "    if c = G: return path",
	    "    for each open neighbour m of c:", "        if g[c] + cost(m) < g[m]:", "            g[m] ← g[c] + cost(m), push (g[m] + h(m), m)" } },
	{ "greedy", " best best-first bestfirst gbfs ", "Greedy best-first search", P_GREEDY, "no",
	  "O((V + E) log V)", "Chasing",
	  "Always expands the cell that looks closest to the goal and ignores the cost so far. Very few expansions, but the path can be long or expensive.",
	  "Fast on open ground, easily fooled by dead ends in `/grid maze`.",
	  { "heap ← [(h(S), S)]", "while heap not empty:", "    c ← pop lowest h", "    if c = G: return path",
	    "    for each open, unseen neighbour m of c:", "        parent[m] ← c, push (h(m), m)" } },
};
#define NPALGS ((int)(sizeof PALGS / sizeof PALGS[0]))

static int manhattan(const GRID * g, int x, int y) { return abs(x - g->gx) + abs(y - g->gy); }

static void path_run(const GRID * g, int alg, GTRACE * t) {
	enum { NEW, OPEN, CLOSED };
	static int gcost[GW * GH], came[GW * GH];
	static unsigned char state[GW * GH];
	FRONT f = {0};
	f.mode = alg == P_BFS ? 0 : alg == P_DFS ? 1 : 2;
	t->nev = t->nst = 0;
	t->found = false;
	t->moves = t->cost = t->expanded = 0;
	for (int i = 0; i < GW * GH; i++) { gcost[i] = 1 << 30; came[i] = -1; state[i] = NEW; }

	int start = g->sy * GW + g->sx, goal = g->gy * GW + g->gx;
	int seq = 0, open = 1, expanded = 0;
	int h0 = manhattan(g, g->sx, g->sy);
	gcost[start] = 0;
	state[start] = OPEN;
	front_push(&f, (PQE){ alg == P_ASTAR || alg == P_GREEDY ? h0 : 0, h0, seq++, start, -1, 0 });
	gev(t, GE_FRONTIER, g->sx, g->sy);
	gstep(t, -1, -1, 0, 1, 0, "Start at **S** (%d,%d), goal **G** (%d,%d), Manhattan distance %d",
	      g->sx, g->sy, g->gx, g->gy, h0);

	while (!front_empty(&f)) {
		PQE e = front_pop(&f);
		if (state[e.node] == CLOSED) continue;
		if (f.mode == 2 && alg != P_GREEDY && e.g > gcost[e.node]) continue;	/* stale entry */
		int x = e.node % GW, y = e.node / GW;
		state[e.node] = CLOSED;
		came[e.node] = e.parent;
		open--;
		expanded++;
		gev(t, GE_VISIT, x, y);

		if (e.node == goal) {
			int moves = 0, cost = 0;
			for (int c = goal; c != start; c = came[c]) {
				moves++;
				cost += cell_cost(g, c % GW, c / GW);
			}
			int * path = xrealloc(NULL, sizeof(int) * (size_t)(moves + 1));
			int k = moves;
			for (int c = goal; c != -1; c = came[c]) path[k--] = c;
			for (int i = 0; i <= moves; i++) gev(t, GE_PATH, path[i] % GW, path[i] / GW);
			free(path);
			t->found = true;
			t->moves = moves;
			t->cost = cost;
			t->expanded = expanded;
			gstep(t, x, y, expanded, open, 1, "Reached **G**: path of %d moves costing %d, %d cells expanded",
			      moves, cost, expanded);
			free(f.v);
			return;
		}

		int pushed = 0;
		for (int k = 0; k < 4; k++) {
			int d = alg == P_DFS ? 3 - k : k;	/* the stack pops in up, right, down, left order */
			int nx = x + DX[d], ny = y + DY[d];
			if (!cell_open(g, nx, ny)) continue;
			int m = ny * GW + nx, h = manhattan(g, nx, ny);
			if (state[m] == CLOSED) continue;
			int ng = alg == P_BFS || alg == P_DFS ? e.g + 1 : e.g + cell_cost(g, nx, ny);
			bool push;
			switch (alg) {
				case P_BFS: case P_GREEDY: push = state[m] == NEW; break;
				case P_DFS: push = true; break;
				default:    push = ng < gcost[m];
			}
			if (!push) continue;
			if (ng < gcost[m]) gcost[m] = ng;
			if (state[m] == NEW) open++;
			state[m] = OPEN;
			int pri = alg == P_DIJKSTRA ? ng : alg == P_ASTAR ? ng + h : alg == P_GREEDY ? h : 0;
			front_push(&f, (PQE){ pri, h, seq++, m, e.node, ng });
			gev(t, GE_FRONTIER, nx, ny);
			pushed++;
		}

		int h = manhattan(g, x, y);
		switch (alg) {
		case P_BFS:
			gstep(t, x, y, expanded, open, 0, "Expand (%d,%d), %d moves from **S** · queue %d · added %d", x, y, e.g, open, pushed);
			break;
		case P_DFS:
			gstep(t, x, y, expanded, open, 0, "Dive into (%d,%d) at depth %d · stack holds %d cells", x, y, e.g, open);
			break;
		case P_DIJKSTRA:
			gstep(t, x, y, expanded, open, 0, "Expand (%d,%d), cheapest so far: g = %d · frontier %d", x, y, e.g, open);
			break;
		case P_ASTAR:
			gstep(t, x, y, expanded, open, 0, "Expand (%d,%d): f = g %d + h %d = %d · frontier %d", x, y, e.g, h, e.g + h, open);
			break;
		default:
			gstep(t, x, y, expanded, open, 0, "Expand (%d,%d), %d steps from **G** as the crow flies · frontier %d", x, y, h, open);
		}
	}
	t->expanded = expanded;
	gstep(t, -1, -1, expanded, 0, 2, "The frontier is empty: **G** cannot be reached, %d cells expanded", expanded);
	free(f.v);
}

#endif
