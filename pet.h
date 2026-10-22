/*
 *	PET.H
 *	-----
 *	Hoot, a pink pixel owl that lives above the prompt. 14x12 pixels drawn
 *	with half blocks (one cell = two stacked pixels), so 14 columns x 6 rows.
 *	Moods: idle (blinks), work (eyes sweep while a search plays), found,
 *	miss, sleep (after a minute without keys).
 *	Part of Search-CLI, coded by Trinh D.D. Nguyen, MIT licensed
 */
#ifndef SEARCHCLI_PET_H
#define SEARCHCLI_PET_H

#define PET_W		14
#define PET_H		12
#define PET_ROWS	(PET_H / 2)
#define PET_SLEEP_MS	60000

enum { PM_IDLE, PM_WORK, PM_FOUND, PM_MISS, PM_SLEEP };

static const char * HOOT[PET_H] = {
	"..OO......OO..",
	"..OOO....OOO..",
	"..OOOOOOOOOO..",
	".OOWWWOOWWWOO.",
	".OOWWWOOWWWOO.",
	".OOWWWOOWWWOO.",
	"..OOOOYYOOOO..",
	"..OoOOOYOOoO..",
	"..OooOOOOooO..",
	"..OoOooooOoO..",
	"...OOOOOOOO...",
	"....Y....Y....",
};

static bool g_pet_on = true;
static int g_pet_mood = PM_IDLE;
static long long g_pet_until = 0;		/* when a found/miss mood ends */
static long long g_pet_last_key = 0;
static char g_pet_say[40] = "";
static long long g_pet_say_until = 0;
static char * g_pet_drawn = NULL;		/* last strip drawn, to skip idle redraws */

static int pet_color(char c) {
	switch (c) {
		case 'O': return 211;		/* pink body */
		case 'o': return 168;		/* deep pink wings */
		case 'W': return 231;
		case 'K': return 16;
		case 'Y': return 221;
		case 'B': return 39;
	}
	return -1;
}

static bool pet_fits(void) {
	return g_pet_on && g_interactive && g_cols >= 60 && g_rows >= 22;
}

/* extra rows the pet strip adds to the live region */
static int pet_extra_rows(void) { return pet_fits() ? PET_ROWS - 1 : 0; }

static void pet_say(const char * text, int ms) {
	snprintf(g_pet_say, sizeof g_pet_say, "%s", text);
	g_pet_say_until = now_ms() + ms;
}

static void pet_set(int mood, const char * text, int ms) {
	g_pet_mood = mood;
	g_pet_until = now_ms() + ms;
	if (text) pet_say(text, ms);
	else g_pet_say_until = 0;			/* the mood's own bubble takes over */
}

/* any key: note the activity and wake Hoot up */
static void pet_wake(void) {
	g_pet_last_key = now_ms();
	if (g_pet_mood == PM_SLEEP) {
		g_pet_mood = PM_IDLE;
		pet_say("hoo?", 1500);
	}
}

static int pet_mood(void) {
	long long t = now_ms();
	if ((g_pet_mood == PM_FOUND || g_pet_mood == PM_MISS) && t > g_pet_until) g_pet_mood = PM_IDLE;
	if (g_pet_mood == PM_IDLE && g_pet_last_key && t - g_pet_last_key > PET_SLEEP_MS) g_pet_mood = PM_SLEEP;
	return g_pet_mood;
}

static void put_px(char r[PET_H][PET_W + 1], int y, int x, const char * s) {
	for (; *s && x < PET_W; s++, x++) r[y][x] = *s;
}

static void hoot_pixels(char r[PET_H][PET_W + 1], int mood, long long f) {
	int shift = mood == PM_WORK && f % 4 < 2;		/* head bob while working */
	for (int y = 0; y < PET_H; y++) {
		int src = y + shift < PET_H ? y + shift : PET_H - 1;
		memcpy(r[y], HOOT[src], PET_W + 1);
	}
	int e = 3 - shift, ex[2] = { 3, 8 };				/* eye rows e..e+2, columns ex..ex+2 */
	switch (mood) {
	case PM_WORK: {
		int dx = (int[]){ -1, 0, 1, 0 }[(f / 2) % 4];
		for (int i = 0; i < 2; i++) put_px(r, e + 1, ex[i] + 1 + dx, "K");
		break;
	}
	case PM_FOUND:
		for (int i = 0; i < 2; i++) { put_px(r, e, ex[i], "OOO"); put_px(r, e + 1, ex[i], "OKO"); put_px(r, e + 2, ex[i], "KOK"); }
		break;
	case PM_MISS:
		put_px(r, e, 3, "KWW"); put_px(r, e + 1, 3, "WKW"); put_px(r, e + 2, 3, "KWW");
		put_px(r, e, 8, "WWK"); put_px(r, e + 1, 8, "WKW"); put_px(r, e + 2, 8, "WWK");
		put_px(r, e + 3, 4, "B");
		break;
	default:
		if (mood == PM_SLEEP || f % 16 == 15) {			/* asleep, or a blink */
			for (int i = 0; i < 2; i++) { put_px(r, e, ex[i], "OOO"); put_px(r, e + 1, ex[i], "KKK"); put_px(r, e + 2, ex[i], "OOO"); }
		} else {
			for (int i = 0; i < 2; i++) put_px(r, e + 1, ex[i] + 1, "K");
		}
	}
}

/* sprite as PET_ROWS lines of half blocks */
static void pet_lines(char out[PET_ROWS][1024], int mood, long long f) {
	char r[PET_H][PET_W + 1];
	hoot_pixels(r, mood, f);
	for (int y = 0; y < PET_ROWS; y++) {
		SB b = {0};
		for (int x = 0; x < PET_W; x++) {
			int t = pet_color(r[2 * y][x]), u = pet_color(r[2 * y + 1][x]);
			if (t < 0 && u < 0) sb_putc(&b, ' ');
			else if (t == u) sb_printf(&b, "%s█" RST, fg(t));
			else if (t < 0) sb_printf(&b, "%s▄" RST, fg(u));
			else if (u < 0) sb_printf(&b, "%s▀" RST, fg(t));
			else sb_printf(&b, "%s%s▀" RST, fg(t), bg(u));
		}
		snprintf(out[y], 1024, "%s", sb_str(&b));
		sb_free(&b);
	}
}

static const char * pet_bubble(int mood, long long f) {
	if (g_pet_say[0] && now_ms() < g_pet_say_until) return g_pet_say;
	switch (mood) {
		case PM_WORK:  return "hoo… looking";
		case PM_SLEEP: return f % 6 < 3 ? "z" : "z Z";
	}
	return NULL;
}

/* the strip above the prompt: speech bubble left of Hoot, `bottom` on the last row */
static void pet_strip(LINES * out, const char * bottom) {
	long long f = now_ms() / 200;
	int mood = pet_mood(), lw = g_cols - 1 - PET_W - 1;
	char sprite[PET_ROWS][1024];
	pet_lines(sprite, mood, f);
	const char * say = pet_bubble(mood, f);
	int sw = say ? vis_width(say) : 0;
	SB line = {0};
	for (int y = 0; y < PET_ROWS; y++) {
		int used = 0;
		if (y == PET_ROWS - 1 && bottom) {
			used = sb_put_clip(&line, bottom, lw);
			sb_puts(&line, RST);
		} else if (say && y >= 1 && y <= 3 && sw + 4 <= lw) {
			sb_pad(&line, lw - sw - 4);
			if (y == 2) sb_printf(&line, "%s│ %s%s %s│", fg(C_FAINT), fg(C_TEXT), say, fg(C_FAINT));
			else {
				sb_printf(&line, "%s%s", fg(C_FAINT), y == 1 ? "╭" : "╰");
				sb_rep(&line, "─", sw + 2);
				sb_puts(&line, y == 1 ? "╮" : "╯");
			}
			sb_puts(&line, RST);
			used = lw;
		}
		sb_pad(&line, lw - used + 1);
		sb_puts(&line, sprite[y]);
		lines_take(out, &line);
	}
	sb_free(&line);
}

/* true when the strip looks different from the last time it was checked */
static bool pet_dirty(void) {
	if (!pet_fits()) return false;
	LINES L = {0};
	pet_strip(&L, NULL);
	SB all = {0};
	for (int i = 0; i < L.n; i++) sb_puts(&all, L.v[i]);
	bool changed = !g_pet_drawn || strcmp(g_pet_drawn, sb_str(&all)) != 0;
	free(g_pet_drawn);
	g_pet_drawn = xstrdup(sb_str(&all));
	sb_free(&all);
	lines_free(&L);
	return changed;
}

#endif
