/*
 *	RENDER.H
 *	--------
 *	Draws one step of an array search (bars, values, probes, live range)
 *	or a grid search (walls, mud, frontier, visited gradient, path) as lines
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_RENDER_H
#define SEARCHCLI_RENDER_H

static void add_clipped(LINES * out, SB * line, int maxw) {
	SB c = {0};
	sb_put_clip(&c, sb_str(line), maxw);
	sb_puts(&c, RST);
	lines_add(out, sb_str(&c));
	sb_free(&c);
	sb_clear(line);
}

/*---- ARRAY -------------------------------*/
static int array_bar_rows(int maxrows, bool narrated) {
	int h = maxrows - (narrated ? 6 : 4);	/* lines besides the bars */
	if (h > 8) h = 8;
	if (h < 2) h = 2;
	return h;
}

/* s == NULL draws the array at rest; k/total number the step */
static void render_array(LINES * out, const ARRAY * A, const STEP * s, int k, int total, int cols, int maxrows) {
	static const char * EIGHTHS[9] = { " ", "▁", "▂", "▃", "▄", "▅", "▆", "▇", "█" };
	int n = A->n, cw = arr_cell_width(A), mn, mx, maxw = cols - 1;
	arr_minmax(A, &mn, &mx);
	int H = array_bar_rows(maxrows, s != NULL), levels = H * 8;
	int lo = s ? s->lo : 0, hi = s ? s->hi : n - 1;
	int col[MAX_N];
	bool probe[MAX_N], hit[MAX_N];
	for (int i = 0; i < n; i++) {
		hit[i] = s && s->kind == EV_FOUND && i == s->result;
		probe[i] = s && !hit[i] && (i == s->p1 || i == s->p2);
		if (hit[i]) col[i] = C_FOUND;
		else if (probe[i]) col[i] = C_PROBE;
		else if (i < lo || i > hi) col[i] = C_FAINT;
		else col[i] = shade(A->a[i] - mn, mx - mn);
	}
	SB line = {0};

	for (int r = 0; r < H; r++) {						/* bars, eighth-block resolution */
		sb_puts(&line, "  ");
		for (int i = 0; i < n; i++) {
			int lvl = 1 + (int)((long)(A->a[i] - mn) * (levels - 1) / (mx > mn ? mx - mn : 1));
			int e = lvl - (H - 1 - r) * 8;
			sb_puts(&line, fg(col[i]));
			sb_rep(&line, EIGHTHS[e <= 0 ? 0 : e >= 8 ? 8 : e], cw - 1);
			sb_putc(&line, ' ');
		}
		add_clipped(out, &line, maxw);
	}

	sb_puts(&line, "  ");
	sb_puts(&line, fg(C_FAINT));
	sb_rep(&line, "─", n * cw - 1);
	add_clipped(out, &line, maxw);

	sb_puts(&line, "  ");								/* values */
	for (int i = 0; i < n; i++) {
		if (hit[i] || probe[i]) sb_printf(&line, BOLD "%s%*d" RST " ", fg(col[i]), cw - 1, A->a[i]);
		else sb_printf(&line, "%s%*d ", fg(i < lo || i > hi ? C_FAINT : C_TEXT), cw - 1, A->a[i]);
	}
	add_clipped(out, &line, maxw);

	sb_puts(&line, "  ");								/* indices */
	sb_puts(&line, fg(240));
	for (int i = 0; i < n; i++) {
		if (digits(i) <= cw - 1) sb_printf(&line, "%*d ", cw - 1, i);
		else sb_pad(&line, cw);
	}
	add_clipped(out, &line, maxw);

	sb_puts(&line, "  ");								/* probe markers and the live range */
	if (lo <= hi && lo >= 0 && hi < n) {
		int start = lo * cw, end = hi * cw + cw - 2, x = 0;
		for (int i = 0; i < n; i++) {
			for (int j = 0; j < cw; j++, x++) {
				bool last = j == cw - 2;
				if (last && hit[i])        sb_printf(&line, "%s✓", fg(C_FOUND));
				else if (last && probe[i]) sb_printf(&line, "%s▲", fg(C_PROBE));
				else if (x == start && x == end) sb_printf(&line, "%s│", fg(C_ACCENT));
				else if (x == start)       sb_printf(&line, "%s╰", fg(C_ACCENT));
				else if (x == end)         sb_printf(&line, "%s╯", fg(C_ACCENT));
				else if (x > start && x < end) sb_printf(&line, "%s─", fg(C_ACCENT));
				else sb_putc(&line, ' ');
			}
		}
		sb_printf(&line, "%s %d left", fg(C_DIM), hi - lo + 1);
	} else {
		for (int i = 0; i < n; i++) {
			sb_pad(&line, cw - 2);
			if (hit[i]) sb_printf(&line, "%s✓ ", fg(C_FOUND));
			else if (probe[i]) sb_printf(&line, "%s▲ ", fg(C_PROBE));
			else sb_puts(&line, "  ");
		}
		if (s) sb_printf(&line, "%s no candidates left", fg(C_DIM));
	}
	add_clipped(out, &line, maxw);

	int shown = (maxw - 2) / cw;
	if (shown < n) {
		sb_printf(&line, "  %s(the window shows %d of %d values: widen it or run /data)", fg(C_WARN), shown, n);
		add_clipped(out, &line, maxw);
	}
	if (s) {
		sb_printf(&line, "  %sstep %d/%d · probes %d · comparisons %d", fg(C_DIM), k + 1, total, s->probes, s->cmps);
		add_clipped(out, &line, maxw);
		sb_puts(&line, "  ");
		markup(&line, s->msg, -1);
		add_clipped(out, &line, maxw);
	}
	sb_free(&line);
}

/*---- GRID --------------------------------*/
enum { GS_NONE, GS_FRONTIER, GS_VISITED, GS_PATH };

/* t == NULL draws the grid at rest */
static void render_grid(LINES * out, const GRID * g, const GTRACE * t, int k, int cols, int maxrows) {
	static unsigned char st[GH][GW];
	static short ord[GH][GW];
	(void)maxrows;
	memset(st, 0, sizeof st);
	int visits = 0, cx = -1, cy = -1;
	const GSTEP * s = t && t->nst ? &t->st[k] : NULL;
	if (s) {
		for (int e = 0; e < s->ev_end; e++) {
			const GEV * v = &t->ev[e];
			if (v->type == GE_FRONTIER) { if (st[v->y][v->x] == GS_NONE) st[v->y][v->x] = GS_FRONTIER; }
			else if (v->type == GE_VISIT) { st[v->y][v->x] = GS_VISITED; ord[v->y][v->x] = (short)visits++; }
			else st[v->y][v->x] = GS_PATH;
		}
		if (!s->done) { cx = s->cx; cy = s->cy; }
	}
	int total = t && t->expanded ? t->expanded : 1, maxw = cols - 1;
	SB line = {0};

	sb_printf(&line, "  %s╭", fg(C_BORDER));
	sb_rep(&line, "─", g->w * 2);
	sb_puts(&line, "╮");
	add_clipped(out, &line, maxw);
	for (int y = 0; y < g->h; y++) {
		sb_printf(&line, "  %s│" RST, fg(C_BORDER));
		for (int x = 0; x < g->w; x++) {
			bool mud = g->c[y][x] == CELL_MUD;
			int c = st[y][x];
			if (x == g->sx && y == g->sy)      sb_printf(&line, "%s%s" BOLD "S " RST, bg(C_ACCENT), fg(16));
			else if (x == g->gx && y == g->gy) sb_printf(&line, "%s%s" BOLD "G " RST, bg(C_ACCENT), fg(16));
			else if (g->c[y][x] == CELL_WALL)  sb_printf(&line, "%s██", fg(240));
			else if (c == GS_PATH)             sb_printf(&line, "%s%s%s" RST, bg(C_PATH), fg(244), mud ? "≈≈" : "  ");
			else if (x == cx && y == cy)       sb_printf(&line, "%s%s" BOLD "◆ " RST, bg(C_ACCENT), fg(16));
			else if (c == GS_VISITED)          sb_printf(&line, "%s%s%s" RST, bg(shade(ord[y][x], total)), fg(16), mud ? "≈≈" : "  ");
			else if (c == GS_FRONTIER)         sb_printf(&line, "%s%s○", fg(mud ? 130 : 231), mud ? "≈" : " ");
			else if (mud)                      sb_printf(&line, "%s≈≈", fg(130));
			else                               sb_printf(&line, "%s ·", fg(237));
		}
		sb_printf(&line, "%s│", fg(C_BORDER));
		add_clipped(out, &line, maxw);
	}
	sb_printf(&line, "  %s╰", fg(C_BORDER));
	sb_rep(&line, "─", g->w * 2);
	sb_puts(&line, "╯");
	add_clipped(out, &line, maxw);

	sb_printf(&line, "  %s%s" BOLD "S" RST "%s start  %s%s" BOLD "G" RST "%s goal  %s██%s wall  %s≈≈%s mud ×%d  %s○%s frontier  %s%s◆ " RST "%s current  ",
	          bg(C_ACCENT), fg(16), fg(C_DIM), bg(C_ACCENT), fg(16), fg(C_DIM),
	          fg(240), fg(C_DIM), fg(130), fg(C_DIM), MUD_COST, fg(231), fg(C_DIM), bg(C_ACCENT), fg(16), fg(C_DIM));
	sb_printf(&line, "%s %s %s " RST "%s visited  %s  " RST "%s path",
	          bg(shade(0, 2)), bg(shade(1, 2)), bg(shade(2, 2)), fg(C_DIM), bg(C_PATH), fg(C_DIM));
	add_clipped(out, &line, maxw);
	if (g->w * 2 + 4 > maxw) {
		sb_printf(&line, "  %s(the grid is wider than the window: widen it or run /grid)", fg(C_WARN));
		add_clipped(out, &line, maxw);
	}

	if (s) {
		sb_printf(&line, "  %sstep %d/%d · expanded %d · frontier %d", fg(C_DIM), k + 1, t->nst, s->expanded, s->frontier);
		add_clipped(out, &line, maxw);
		sb_puts(&line, "  ");
		markup(&line, s->msg, -1);
		add_clipped(out, &line, maxw);
	}
	sb_free(&line);
}

#endif
