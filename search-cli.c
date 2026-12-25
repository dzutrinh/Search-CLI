/*
 *	SEARCH-CLI.C
 *	-----------
 *	Search algorithm visualizations in a chat-style terminal UI
 *	Version 0.1.0
 *	Coded by Trinh D.D. Nguyen
 *	MIT licensed
 *
 *	Compile:
 *		make
 *	or:
 *		cc -O2 -std=c99 search-cli.c -o search-cli -lm
 *
 *	A companion to Sort-CLI: same terminal-only approach, same color
 *	gradients, but interactive. Type slash commands or plain requests
 *	("binary 42", "astar on a maze") and watch the search step by step.
 */

#include "search-cli.h"

static void app_version(void) {
	printf("Search-CLI %s (%s)\nCoded by Trinh D.D. Nguyen\n", APP_VERSION, APP_PLATFORM);
	exit(0);
}

static void app_help(void) {
	printf("Search-CLI - Search Algorithm Visualizations\n");
	printf("=============================================\n\n");
	printf("USAGE:\n");
	printf("  search-cli [OPTIONS]\n\n");
	printf("OPTIONS:\n");
	printf("  -v, --version          Display program version information\n");
	printf("  -h, --help             Display this help message\n");
	printf("  -s, --speed <ms>       Delay per animation step (default: 300, range 10-5000)\n");
	printf("      --seed <n>         Make generated data and targets reproducible\n");
	printf("  -g, --gradient <name>  Color gradient preset (rainbow, viridis, plasma, inferno, ...)\n");
	printf("      --truecolor        Smooth 24-bit gradients (default when COLORTERM=truecolor)\n");
	printf("      --256              Use the 256-color palette\n");
	printf("      --no-color         Plain output (also when NO_COLOR is set, or when the output goes\n");
	printf("                         to a file or pipe without --truecolor or --256)\n\n");
	printf("Inside the app type /help. Requests can also be piped in, one per line:\n");
	printf("  printf '/data uniform\\n/compare\\n' | search-cli\n\n");
	printf("ARRAY SEARCHES:\n  linear, binary, leftmost, jump, interpolation, exponential, fibonacci, ternary\n\n");
	printf("PATH SEARCHES:\n  bfs, dfs, dijkstra, astar, greedy\n\n");
	printf("REQUIREMENTS:\n");
	printf("  macOS or Linux with a UTF-8, 256-color terminal\n");
	printf("  Windows 10 (build 10586) or later for VT support\n");
	exit(0);
}

static long number_arg(int argc, char ** argv, int i, long lo, long hi) {
	char * end;
	if (i + 1 >= argc) {
		fprintf(stderr, "Error: %s requires a value\nUse --help for usage information\n", argv[i]);
		exit(1);
	}
	long v = strtol(argv[i + 1], &end, 10);
	if (end == argv[i + 1] || *end || v < lo || v > hi) {
		fprintf(stderr, "Error: invalid value '%s' for %s (allowed %ld-%ld)\n", argv[i + 1], argv[i], lo, hi);
		exit(1);
	}
	return v;
}

static void app_params(int argc, char ** argv) {
	const char * nc = getenv("NO_COLOR");
	if (nc && *nc) g_color = false;
	rng_seed((unsigned long long)time(NULL));
	grad_init();
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-v") || !strcmp(argv[i], "--version")) app_version();
		else if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) app_help();
		else if (!strcmp(argv[i], "-s") || !strcmp(argv[i], "--speed")) g_speed = (int)number_arg(argc, argv, i++, 10, 5000);
		else if (!strcmp(argv[i], "--seed")) rng_seed((unsigned long long)number_arg(argc, argv, i++, 0, 2147483647L));
		else if (!strcmp(argv[i], "--no-color")) g_color = false;
		else if (!strcmp(argv[i], "--truecolor")) { g_truecolor = g_force_color = true; grad_build(); }
		else if (!strcmp(argv[i], "--256")) { g_truecolor = false; g_force_color = true; grad_build(); }
		else if (!strcmp(argv[i], "-g") || !strcmp(argv[i], "--gradient")) {
			int p = i + 1 < argc ? grad_find(argv[i + 1]) : -1;
			if (p < 0) {
				fprintf(stderr, "Error: --gradient needs a preset name:");
				for (int k = 0; k < NGPRESETS; k++) fprintf(stderr, " %s", GPRESETS[k].name);
				fprintf(stderr, "\n");
				exit(1);
			}
			bool tc = g_truecolor;
			grad_use_preset(p);
			g_truecolor = tc;
			grad_build();
			i++;
		}
		else {
			fprintf(stderr, "Error: unknown option '%s'\nUse --help for usage information\n", argv[i]);
			exit(1);
		}
	}
}

int main(int argc, char ** argv) {
	app_params(argc, argv);
	if (!term_start()) {
		fprintf(stderr, "Search-CLI needs a terminal with VT/ANSI support (Windows 10 1511 or later).\n");
		return 1;
	}
	app_setup();
	repl();
	term_restore();
	return 0;
}
