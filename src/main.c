#define _POSIX_C_SOURCE 200809L
#include "config.h"
#include "ha.h"
#include "ui.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef OFHA_VERSION
#define OFHA_VERSION "1.2.1"
#endif

static void usage(const char *program) {
	printf("Usage: %s [--config PATH] [--check]\n", program);
	printf("       %s --version\n", program);
}

static bool parse_arguments(int argc, char **argv, char *config_path, size_t config_size,
                            bool *check) {
	*check = false;
	const char *home = getenv("HOME");
	snprintf(config_path, config_size, "%s/config.json", home && home[0] ? home : ".");
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--config")) {
			if (++i >= argc) {
				usage(argv[0]);
				return false;
			}
			if (strlen(argv[i]) >= config_size) {
				fprintf(stderr, "configuration path is too long\n");
				return false;
			}
			snprintf(config_path, config_size, "%s", argv[i]);
		} else if (!strcmp(argv[i], "--check")) {
			*check = true;
		} else if (!strcmp(argv[i], "--version")) {
			printf("%s\n", OFHA_VERSION);
			exit(EXIT_SUCCESS);
		} else if (!strcmp(argv[i], "--help")) {
			usage(argv[0]);
			exit(EXIT_SUCCESS);
		} else {
			usage(argv[0]);
			return false;
		}
	}
	return true;
}

int main(int argc, char **argv) {
	char config_path[1024];
	bool check;
	if (!parse_arguments(argc, argv, config_path, sizeof config_path, &check))
		return EXIT_FAILURE;
	DashboardConfig config;
	char error[512];
	if (!config_load(config_path, &config, error, sizeof error)) {
		fprintf(stderr, "Configuration error: %s\n", error);
		return EXIT_FAILURE;
	}
	if (check) {
		printf("Configuration OK: %s (%zu cards)\n", config_path, config.card_count);
		return EXIT_SUCCESS;
	}
	HaClient ha;
	if (!ha_init(&ha, &config, error, sizeof error)) {
		fprintf(stderr, "Home Assistant client error: %s\n", error);
		return EXIT_FAILURE;
	}
	DashboardUi ui;
	if (!ui_init(&ui, &config, &ha, error, sizeof error)) {
		fprintf(stderr, "Display error: %s\n", error);
		ha_destroy(&ha);
		return EXIT_FAILURE;
	}
	bool running = true;
	uint32_t last_clock_draw = 0;
	ui_render(&ui);
	while (running) {
		ha_service(&ha);
		SDL_Event event;
		while (SDL_PollEvent(&event))
			running = ui_handle_event(&ui, &event);
		uint32_t now = SDL_GetTicks();
		bool ha_dirty = ha_consume_dirty(&ha);
		bool ui_dirty = ui_consume_dirty(&ui);
		if (ha_dirty || ui_dirty || now - last_clock_draw >= 1000) {
			ui_render(&ui);
			last_clock_draw = now;
		}
	}
	ui_destroy(&ui);
	ha_destroy(&ha);
	return EXIT_SUCCESS;
}
