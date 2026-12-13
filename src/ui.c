#include "ui.h"
#include "ha.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct {
	unsigned char r, g, b, a;
} Color;

static const Color BG = { 12, 19, 28, 255 };
static const Color HEADER = { 9, 15, 22, 255 };
static const Color CARD = { 22, 35, 49, 255 };
static const Color CARD_ALT = { 26, 42, 58, 255 };
static const Color BORDER = { 47, 67, 85, 255 };
static const Color TEXT = { 235, 241, 246, 255 };
static const Color MUTED = { 157, 174, 190, 255 };
static const Color BLUE = { 48, 169, 227, 255 };
static const Color GREEN = { 66, 190, 117, 255 };
static const Color AMBER = { 242, 177, 67, 255 };
static const Color RED = { 232, 92, 92, 255 };

static const unsigned char font[][7] = {
	['A'] = {14,17,17,31,17,17,17}, ['B'] = {30,17,17,30,17,17,30},
	['C'] = {14,17,16,16,16,17,14}, ['D'] = {30,17,17,17,17,17,30},
	['E'] = {31,16,16,30,16,16,31}, ['F'] = {31,16,16,30,16,16,16},
	['G'] = {14,17,16,23,17,17,15}, ['H'] = {17,17,17,31,17,17,17},
	['I'] = {14,4,4,4,4,4,14}, ['J'] = {7,2,2,2,2,18,12},
	['K'] = {17,18,20,24,20,18,17}, ['L'] = {16,16,16,16,16,16,31},
	['M'] = {17,27,21,21,17,17,17}, ['N'] = {17,25,21,19,17,17,17},
	['O'] = {14,17,17,17,17,17,14}, ['P'] = {30,17,17,30,16,16,16},
	['Q'] = {14,17,17,17,21,18,13}, ['R'] = {30,17,17,30,20,18,17},
	['S'] = {15,16,16,14,1,1,30}, ['T'] = {31,4,4,4,4,4,4},
	['U'] = {17,17,17,17,17,17,14}, ['V'] = {17,17,17,17,17,10,4},
	['W'] = {17,17,17,21,21,21,10}, ['X'] = {17,17,10,4,10,17,17},
	['Y'] = {17,17,10,4,4,4,4}, ['Z'] = {31,1,2,4,8,16,31},
	['0'] = {14,17,19,21,25,17,14}, ['1'] = {4,12,4,4,4,4,14},
	['2'] = {14,17,1,2,4,8,31}, ['3'] = {30,1,1,14,1,1,30},
	['4'] = {2,6,10,18,31,2,2}, ['5'] = {31,16,16,30,1,1,30},
	['6'] = {14,16,16,30,17,17,14}, ['7'] = {31,1,2,4,8,8,8},
	['8'] = {14,17,17,14,17,17,14}, ['9'] = {14,17,17,15,1,1,14},
	[' '] = {0,0,0,0,0,0,0}, ['-'] = {0,0,0,31,0,0,0},
	['+'] = {0,4,4,31,4,4,0}, ['/'] = {1,1,2,4,8,16,16},
	[':'] = {0,4,4,0,4,4,0}, ['.'] = {0,0,0,0,0,12,12},
	['%'] = {25,25,2,4,8,19,19}, ['?'] = {14,17,1,2,4,0,4},
	['_'] = {0,0,0,0,0,0,31}, ['('] = {2,4,8,8,8,4,2},
	[')'] = {8,4,2,2,2,4,8}, ['='] = {0,0,31,0,31,0,0},
	[','] = {0,0,0,0,4,4,8}, ['!'] = {4,4,4,4,4,0,4}
};

static void set_color(SDL_Renderer *renderer, Color color) {
	SDL_SetRenderDrawColor(renderer, color.r, color.g, color.b, color.a);
}

static void fill(SDL_Renderer *renderer, SDL_Rect rect, Color color) {
	set_color(renderer, color);
	SDL_RenderFillRect(renderer, &rect);
}

static void outline(SDL_Renderer *renderer, SDL_Rect rect, Color color) {
	set_color(renderer, color);
	SDL_RenderDrawRect(renderer, &rect);
}

static void glyph(SDL_Renderer *renderer, int x, int y, char c, int scale, Color color) {
	if (c >= 'a' && c <= 'z')
		c = (char)(c - 'a' + 'A');
	unsigned index = (unsigned char)c;
	const unsigned char *bits = index < sizeof font / sizeof font[0] ? font[index] : font['?'];
	set_color(renderer, color);
	for (int row = 0; row < 7; row++)
		for (int column = 0; column < 5; column++)
			if (bits[row] & (1u << (4 - column))) {
				SDL_Rect pixel = { x + column * scale, y + row * scale, scale, scale };
				SDL_RenderFillRect(renderer, &pixel);
			}
}

static int text_width(const char *text, int scale) {
	return text ? (int)strlen(text) * 6 * scale : 0;
}

static void text(SDL_Renderer *renderer, int x, int y, const char *value, int scale, Color color) {
	if (!value)
		return;
	for (; *value; value++, x += 6 * scale)
		glyph(renderer, x, y, *value, scale, color);
}

static void text_clipped(SDL_Renderer *renderer, int x, int y, const char *value,
                         int max_width, int scale, Color color) {
	if (!value)
		return;
	int max_chars = max_width / (6 * scale);
	size_t length = strlen(value);
	if ((int)length <= max_chars) {
		text(renderer, x, y, value, scale, color);
		return;
	}
	char buffer[128];
	if (max_chars < 1)
		return;
	if (max_chars > (int)sizeof buffer - 4)
		max_chars = (int)sizeof buffer - 4;
	size_t shown = (size_t)max_chars;
	if (shown > 3) {
		memcpy(buffer, value, shown - 3);
		memcpy(buffer + shown - 3, "...", 3);
		buffer[shown] = '\0';
	} else {
		memcpy(buffer, value, shown);
		buffer[shown] = '\0';
	}
	text(renderer, x, y, buffer, scale, color);
}

static UiHitTarget *add_target(DashboardUi *ui, UiHitType type, size_t card, SDL_Rect rect) {
	if (ui->target_count >= sizeof ui->targets / sizeof ui->targets[0])
		return NULL;
	UiHitTarget *target = &ui->targets[ui->target_count++];
	*target = (UiHitTarget){ type, card, rect, 0 };
	return target;
}

static bool contains(const SDL_Rect *rect, int x, int y) {
	return x >= rect->x && x < rect->x + rect->w && y >= rect->y && y < rect->y + rect->h;
}

static void card_box(DashboardUi *ui, SDL_Rect rect) {
	fill(ui->renderer, rect, CARD);
	outline(ui->renderer, rect, BORDER);
}

static void render_button(DashboardUi *ui, SDL_Rect rect, const char *label, Color color) {
	fill(ui->renderer, rect, CARD_ALT);
	outline(ui->renderer, rect, color);
	int width = text_width(label, 2);
	text(ui->renderer, rect.x + (rect.w - width) / 2, rect.y + (rect.h - 14) / 2,
	     label, 2, color);
}

static const char *display_name(const DashboardCard *card) {
	return card->friendly_name[0] ? card->friendly_name : card->label;
}

static void render_weather(DashboardUi *ui, const DashboardCard *card, SDL_Rect rect) {
	card_box(ui, rect);
	bool compact = rect.h < 100;
	int label_y = rect.y + (compact ? 9 : 14);
	int label_scale = compact ? 1 : 2;
	text_clipped(ui->renderer, rect.x + 16, label_y, display_name(card), rect.w - 32,
	             label_scale, MUTED);
	if (!card->available) {
		text(ui->renderer, rect.x + 16, rect.y + (compact ? 34 : 64),
		     card->configured ? "WAITING" : "NO DATA", compact ? 2 : 3, MUTED);
		return;
	}
	char temperature[48];
	if (card->temperature > -1000) {
		const char *unit = card->unit[0] ? card->unit :
		                   card->temperature_unit[0] ? card->temperature_unit : "C";
		snprintf(temperature, sizeof temperature, "%.0f %s", card->temperature, unit);
	}
	else
		snprintf(temperature, sizeof temperature, "%s", card->state);
	int temperature_scale = compact ? 3 : 5;
	text(ui->renderer, rect.x + 16, rect.y + (compact ? 26 : 54), temperature,
	     temperature_scale, TEXT);
	int detail_y = rect.y + (compact ? 53 : 116);
	text_clipped(ui->renderer, rect.x + 16, detail_y, card->detail, rect.w - 130,
	             compact ? 1 : 2, BLUE);
	if (card->humidity >= 0) {
		char humidity[48];
		snprintf(humidity, sizeof humidity, "%d%% HUMIDITY", card->humidity);
		int scale = compact ? 1 : 2;
		int x = rect.x + rect.w - text_width(humidity, scale) - 16;
		text(ui->renderer, x, detail_y, humidity, scale, MUTED);
	}
}

static void render_info(DashboardUi *ui, const DashboardCard *card, SDL_Rect rect) {
	text_clipped(ui->renderer, rect.x, rect.y, display_name(card), rect.w - 90, 2, MUTED);
	char value[112];
	snprintf(value, sizeof value, "%s%s%s", card->available ? card->state : "WAITING",
	         card->unit[0] ? " " : "", card->unit);
	text_clipped(ui->renderer, rect.x, rect.y + 26, value, rect.w, 3, card->available ? TEXT : MUTED);
}

static void render_lights(DashboardUi *ui, SDL_Rect rect) {
	card_box(ui, rect);
	text(ui->renderer, rect.x + 16, rect.y + 14, "LIGHTS", 2, MUTED);
	int index = 0;
	for (size_t i = 0; i < ui->config->card_count; i++) {
		const DashboardCard *card = &ui->config->cards[i];
		if (card->type != CARD_LIGHT)
			continue;
		SDL_Rect row = { rect.x + 12, rect.y + 46 + index * 47, rect.w - 24, 39 };
		Color state_color = !card->available ? MUTED :
		                    (!strcmp(card->state, "on") ? GREEN : MUTED);
		fill(ui->renderer, row, CARD_ALT);
		outline(ui->renderer, row, state_color);
		SDL_Rect lamp = { row.x + 12, row.y + 12, 14, 14 };
		fill(ui->renderer, lamp, state_color);
		text_clipped(ui->renderer, row.x + 38, row.y + 12, display_name(card),
		             row.w - 118, 2, TEXT);
		const char *state = card->available ? (!strcmp(card->state, "on") ? "ON" : "OFF") : "WAIT";
		int state_x = row.x + row.w - text_width(state, 2) - 12;
		text(ui->renderer, state_x, row.y + 12, state, 2, state_color);
		add_target(ui, UI_HIT_LIGHT, i, row);
		index++;
		if (index == 4)
			break;
	}
	if (!index)
		text(ui->renderer, rect.x + 16, rect.y + 64, "NO LIGHTS", 3, MUTED);
}

static void render_media(DashboardUi *ui, SDL_Rect rect) {
	card_box(ui, rect);
	text(ui->renderer, rect.x + 16, rect.y + 14, "MEDIA", 2, MUTED);
	const DashboardCard *card = NULL;
	size_t card_index = 0;
	for (size_t i = 0; i < ui->config->card_count; i++)
		if (ui->config->cards[i].type == CARD_MEDIA_PLAYER) {
			card = &ui->config->cards[i];
			card_index = i;
			break;
		}
	if (!card) {
		text(ui->renderer, rect.x + 16, rect.y + 60, "NO PLAYER", 3, MUTED);
		return;
	}
	const char *title = card->detail[0] ? card->detail : display_name(card);
	text_clipped(ui->renderer, rect.x + 16, rect.y + 45, title, rect.w - 32, 2, TEXT);
	int volume_percent = card->volume_level >= 0 ? (int)(card->volume_level * 100 + 0.5) : 0;
	char volume[32];
	snprintf(volume, sizeof volume, "%d%%", volume_percent);
	SDL_Rect rail = { rect.x + 68, rect.y + 82, rect.w - 200, 10 };
	fill(ui->renderer, rail, BORDER);
	SDL_Rect amount = rail;
	amount.w = rail.w * volume_percent / 100;
	fill(ui->renderer, amount, BLUE);
	text(ui->renderer, rail.x + rail.w + 10, rail.y - 2, volume, 2, MUTED);
	SDL_Rect minus = { rect.x + 16, rect.y + 105, 42, 34 };
	SDL_Rect play = { rect.x + 76, rect.y + 105, 82, 34 };
	SDL_Rect plus = { rect.x + 176, rect.y + 105, 42, 34 };
	render_button(ui, minus, "-", BLUE);
	render_button(ui, play, "PLAY", card->available ? GREEN : MUTED);
	render_button(ui, plus, "+", BLUE);
	UiHitTarget *target = add_target(ui, UI_HIT_MEDIA_PREVIOUS, card_index, minus);
	if (target)
		target->volume = card->volume_level >= 0 ? card->volume_level - 0.05 : 0.45;
	add_target(ui, UI_HIT_MEDIA_PLAY, card_index, play);
	target = add_target(ui, UI_HIT_MEDIA_NEXT, card_index, plus);
	if (target)
		target->volume = card->volume_level >= 0 ? card->volume_level + 0.05 : 0.55;
}

bool ui_init(DashboardUi *ui, DashboardConfig *config, HaClient *ha,
             char *error, size_t error_size) {
	memset(ui, 0, sizeof *ui);
	ui->config = config;
	ui->ha = ha;
	ui->pressed_target = -1;
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS) != 0) {
		snprintf(error, error_size, "SDL_Init: %s", SDL_GetError());
		return false;
	}
	ui->window = SDL_CreateWindow("Home Assistant",
	                              SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
	                              800, 480, SDL_WINDOW_SHOWN | SDL_WINDOW_FULLSCREEN);
	if (!ui->window) {
		snprintf(error, error_size, "SDL_CreateWindow: %s", SDL_GetError());
		ui_destroy(ui);
		return false;
	}
	ui->renderer = SDL_CreateRenderer(ui->window, -1, SDL_RENDERER_SOFTWARE);
	if (!ui->renderer) {
		snprintf(error, error_size, "SDL_CreateRenderer: %s", SDL_GetError());
		ui_destroy(ui);
		return false;
	}
	SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
	return true;
}

void ui_destroy(DashboardUi *ui) {
	if (ui->renderer) {
		SDL_DestroyRenderer(ui->renderer);
		ui->renderer = NULL;
	}
	if (ui->window) {
		SDL_DestroyWindow(ui->window);
		ui->window = NULL;
	}
	SDL_Quit();
}

bool ui_handle_event(DashboardUi *ui, const SDL_Event *event) {
	if (event->type == SDL_QUIT)
		return false;
	if (event->type == SDL_KEYDOWN && event->key.keysym.sym == SDLK_ESCAPE)
		return false;
	if (event->type == SDL_MOUSEBUTTONUP && event->button.button == SDL_BUTTON_LEFT) {
		for (size_t i = 0; i < ui->target_count; i++) {
			UiHitTarget *target = &ui->targets[i];
			if (!contains(&target->rect, event->button.x, event->button.y))
				continue;
			DashboardCard *card = &ui->config->cards[target->card];
			switch (target->type) {
			case UI_HIT_LIGHT:
				ha_light_toggle(ui->ha, card);
				break;
			case UI_HIT_MEDIA_PLAY:
				ha_media_toggle(ui->ha, card);
				break;
			case UI_HIT_MEDIA_PREVIOUS:
			case UI_HIT_MEDIA_NEXT:
				if (ha_media_volume(ui->ha, card, target->volume))
					card->volume_level = target->volume < 0 ? 0 :
					                     target->volume > 1 ? 1 : target->volume;
				break;
			case UI_HIT_NONE:
				break;
			}
			break;
		}
	}
	return true;
}

void ui_render(DashboardUi *ui) {
	set_color(ui->renderer, BG);
	SDL_RenderClear(ui->renderer);
	SDL_Rect header = { 0, 0, 800, 44 };
	fill(ui->renderer, header, HEADER);
	text(ui->renderer, 14, 13, "HOME ASSISTANT", 2, TEXT);
	const char *status = ha_status(ui->ha);
	Color status_color = ha_has_error(ui->ha) ? RED : ha_is_ready(ui->ha) ? GREEN : AMBER;
	text_clipped(ui->renderer, 230, 15, status, 430, 2, status_color);
	time_t now = time(NULL);
	struct tm local;
#ifdef _WIN32
	localtime_s(&local, &now);
#else
	localtime_r(&now, &local);
#endif
	char clock[16];
	strftime(clock, sizeof clock, "%H:%M", &local);
	text(ui->renderer, 720, 13, clock, 2, TEXT);

	ui->target_count = 0;
	size_t weather_count = 0;
	for (size_t i = 0; i < ui->config->card_count; i++) {
		CardType type = ui->config->cards[i].type;
		weather_count += type == CARD_WEATHER;
	}
	SDL_Rect weather_box = { 12, 56, 378, 146 };
	SDL_Rect light_box = { 402, 56, 386, 240 };
	SDL_Rect info_box = { 12, 214, 378, 254 };
	SDL_Rect media_box = { 402, 308, 386, 160 };
	if (weather_count) {
		size_t index = 0;
		int height = (weather_box.h - 8 * ((int)weather_count - 1)) / (int)weather_count;
		for (size_t i = 0; i < ui->config->card_count; i++)
			if (ui->config->cards[i].type == CARD_WEATHER) {
				SDL_Rect rect = { weather_box.x, weather_box.y + (int)index * (height + 8),
				                  weather_box.w, height };
				render_weather(ui, &ui->config->cards[i], rect);
				index++;
				if (index == 2)
					break;
			}
	}
	render_lights(ui, light_box);
	card_box(ui, info_box);
	text(ui->renderer, info_box.x + 16, info_box.y + 14, "INFORMATION", 2, MUTED);
	size_t shown_info = 0;
	for (size_t i = 0; i < ui->config->card_count; i++)
		if (ui->config->cards[i].type == CARD_INFO) {
			SDL_Rect rect = { info_box.x + 16, info_box.y + 46 + (int)shown_info * 56,
			                  info_box.w - 32, 48 };
			render_info(ui, &ui->config->cards[i], rect);
			shown_info++;
			if (shown_info == 3)
				break;
		}
	if (!shown_info)
		text(ui->renderer, info_box.x + 16, info_box.y + 62, "NO INFORMATION", 3, MUTED);
	render_media(ui, media_box);
	SDL_RenderPresent(ui->renderer);
}
