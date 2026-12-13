#ifndef OFHA_UI_H
#define OFHA_UI_H

#include "config.h"

#include <SDL2/SDL.h>
#include <stdbool.h>

typedef struct HaClient HaClient;

typedef enum {
	UI_HIT_NONE,
	UI_HIT_LIGHT,
	UI_HIT_MEDIA_PREVIOUS,
	UI_HIT_MEDIA_PLAY,
	UI_HIT_MEDIA_NEXT
} UiHitType;

typedef struct {
	UiHitType type;
	size_t card;
	SDL_Rect rect;
	double volume;
} UiHitTarget;

typedef struct {
	SDL_Window *window;
	SDL_Renderer *renderer;
	UiHitTarget targets[64];
	size_t target_count;
	DashboardConfig *config;
	HaClient *ha;
	int pressed_target;
} DashboardUi;

bool ui_init(DashboardUi *ui, DashboardConfig *config, HaClient *ha,
             char *error, size_t error_size);
void ui_destroy(DashboardUi *ui);
bool ui_handle_event(DashboardUi *ui, const SDL_Event *event);
void ui_render(DashboardUi *ui);

#endif
