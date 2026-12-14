#include "ui.h"
#include "ha.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

typedef struct {
	unsigned char r, g, b, a;
} Color;

static const Color BG = { 8, 10, 14, 255 };
static const Color CARD = { 22, 26, 31, 255 };
static const Color CARD_HOVER = { 31, 38, 46, 255 };
static const Color BORDER = { 56, 63, 71, 255 };
static const Color TEXT = { 247, 248, 250, 255 };
static const Color MUTED = { 158, 166, 176, 255 };
static const Color BLUE = { 72, 169, 255, 255 };
static const Color GREEN = { 90, 205, 126, 255 };
static const Color AMBER = { 240, 184, 84, 255 };
static const Color RED = { 235, 92, 92, 255 };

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

static void line(SDL_Renderer *renderer, int x1, int y1, int x2, int y2, Color color) {
	set_color(renderer, color);
	SDL_RenderDrawLine(renderer, x1, y1, x2, y2);
}

static void rounded_fill(SDL_Renderer *renderer, SDL_Rect rect, int radius, Color color) {
	if (radius < 1) {
		fill(renderer, rect, color);
		return;
	}
	if (radius > rect.w / 2)
		radius = rect.w / 2;
	if (radius > rect.h / 2)
		radius = rect.h / 2;
	set_color(renderer, color);
	for (int row = 0; row < rect.h; row++) {
		int inset = 0;
		int dy = row < radius ? radius - row - 1 :
		         row >= rect.h - radius ? row - (rect.h - radius) : -1;
		if (dy >= 0)
			inset = radius - (int)(sqrt((double)(radius * radius - dy * dy)) + 0.5);
		SDL_Rect line_rect = { rect.x + inset, rect.y + row,
		                       rect.w - inset * 2, 1 };
		SDL_RenderFillRect(renderer, &line_rect);
	}
}

static void rounded_box(SDL_Renderer *renderer, SDL_Rect rect, int radius,
                        Color surface, Color border) {
	rounded_fill(renderer, rect, radius, border);
	SDL_Rect inner = { rect.x + 1, rect.y + 1, rect.w - 2, rect.h - 2 };
	rounded_fill(renderer, inner, radius > 1 ? radius - 1 : 1, surface);
}

static void disk(SDL_Renderer *renderer, int center_x, int center_y,
                 int radius, Color color) {
	SDL_Rect bounds = { center_x - radius, center_y - radius, radius * 2, radius * 2 };
	rounded_fill(renderer, bounds, radius, color);
}

static void panel(DashboardUi *ui, SDL_Rect rect, Color accent) {
	rounded_box(ui->renderer, rect, 16, CARD, BORDER);
	SDL_Rect accent_pill = { rect.x + 16, rect.y + 11, 28, 4 };
	rounded_fill(ui->renderer, accent_pill, 2, accent);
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

static void render_button(DashboardUi *ui, SDL_Rect rect, const char *label, Color color) {
	rounded_box(ui->renderer, rect, 10, CARD_HOVER, color);
	int width = text_width(label, 2);
	text(ui->renderer, rect.x + (rect.w - width) / 2, rect.y + (rect.h - 14) / 2,
	     label, 2, color);
}

static void text_centered(SDL_Renderer *renderer, SDL_Rect rect, int y,
                          const char *value, int scale, Color color) {
	int width = text_width(value, scale);
	text(renderer, rect.x + (rect.w - width) / 2, y, value, scale, color);
}

static void draw_bulb(DashboardUi *ui, int x, int y, Color color) {
	SDL_Rect bulb = { x + 7, y, 18, 18 };
	fill(ui->renderer, bulb, color);
	SDL_Rect neck = { x + 12, y + 18, 8, 7 };
	fill(ui->renderer, neck, color);
	SDL_Rect base = { x + 9, y + 25, 14, 3 };
	fill(ui->renderer, base, MUTED);
}

static void draw_music_note(DashboardUi *ui, int x, int y, Color color) {
	SDL_Rect stem = { x + 18, y, 5, 25 };
	fill(ui->renderer, stem, color);
	SDL_Rect flag = { x + 23, y, 18, 5 };
	fill(ui->renderer, flag, color);
	SDL_Rect note = { x, y + 22, 14, 11 };
	fill(ui->renderer, note, color);
}

static void draw_weather_icon(DashboardUi *ui, int x, int y, Color color) {
	SDL_Rect base = { x + 9, y + 25, 50, 23 };
	fill(ui->renderer, base, color);
	SDL_Rect left = { x, y + 31, 30, 17 };
	fill(ui->renderer, left, color);
	SDL_Rect right = { x + 42, y + 30, 30, 18 };
	fill(ui->renderer, right, color);
	SDL_Rect top = { x + 22, y + 10, 30, 35 };
	fill(ui->renderer, top, color);
	SDL_Rect shadow = { x + 26, y + 16, 22, 20 };
	fill(ui->renderer, shadow, CARD);
	line(ui->renderer, x + 62, y + 5, x + 62, y - 2, AMBER);
	line(ui->renderer, x + 77, y + 20, x + 84, y + 20, AMBER);
	line(ui->renderer, x + 74, y + 8, x + 79, y + 3, AMBER);
}

static double slider_value(const SDL_Rect *rail, int x) {
	double value = (double)(x - rail->x) / (double)rail->w;
	return value < 0 ? 0 : value > 1 ? 1 : value;
}

static void draw_slider(DashboardUi *ui, SDL_Rect rail, double fraction, Color accent) {
	if (fraction < 0)
		fraction = 0;
	if (fraction > 1)
		fraction = 1;
	SDL_Rect amount = rail;
	amount.w = (int)(rail.w * fraction);
	rounded_fill(ui->renderer, rail, rail.h / 2, BORDER);
	rounded_fill(ui->renderer, amount, rail.h / 2, accent);
	int center_x = rail.x + amount.w;
	center_x = center_x < rail.x + 8 ? rail.x + 8 : center_x;
	center_x = center_x > rail.x + rail.w - 8 ? rail.x + rail.w - 8 : center_x;
	disk(ui->renderer, center_x, rail.y + rail.h / 2, 8, TEXT);
}

static const char *display_name(const DashboardCard *card) {
	return card->friendly_name[0] ? card->friendly_name : card->label;
}

static void render_weather(DashboardUi *ui, const DashboardCard *card, SDL_Rect rect) {
	panel(ui, rect, BLUE);
	bool compact = rect.h < 130;
	int pad = compact ? 14 : 24;
	text_clipped(ui->renderer, rect.x + pad, rect.y + 14, display_name(card),
	             rect.w - pad * 2, 2, TEXT);
	if (!card->available) {
		text_centered(ui->renderer, rect, rect.y + rect.h / 2 - 7,
		              card->configured ? "WAITING FOR DATA" : "NO WEATHER", 2, MUTED);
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
	int temperature_scale = compact ? 4 : 6;
	if (compact) {
		text(ui->renderer, rect.x + 20, rect.y + 42, temperature, temperature_scale, TEXT);
		text_clipped(ui->renderer, rect.x + 196, rect.y + 55, card->detail,
		             rect.w - 216, 2, BLUE);
	} else {
		draw_weather_icon(ui, rect.x + 26, rect.y + 54, TEXT);
		text(ui->renderer, rect.x + 132, rect.y + 62, temperature,
		     temperature_scale, TEXT);
		text_clipped(ui->renderer, rect.x + 24, rect.y + 144, card->detail,
		             rect.w - 48, 2, BLUE);
	}
	if (card->humidity >= 0) {
		char humidity[48];
		snprintf(humidity, sizeof humidity, "%d%%", card->humidity);
		int y = compact ? rect.y + 43 : rect.y + 112;
		int x = rect.x + rect.w - 22 - text_width(humidity, 2);
		text(ui->renderer, x, y, humidity, 2, MUTED);
	}
}

static void render_clock(DashboardUi *ui, SDL_Rect rect) {
	panel(ui, rect, BLUE);
	text(ui->renderer, rect.x + 18, rect.y + 15, "HOME VIEW", 2, TEXT);
	const char *status = ha_status(ui->ha);
	Color status_color = ha_has_error(ui->ha) ? RED : ha_is_ready(ui->ha) ? GREEN : AMBER;
	SDL_Rect dot = { rect.x + rect.w - 24, rect.y + 17, 8, 8 };
	fill(ui->renderer, dot, status_color);
	time_t now = time(NULL);
	struct tm local;
#ifdef _WIN32
	localtime_s(&local, &now);
#else
	localtime_r(&now, &local);
#endif
	char clock[16], date[32];
	strftime(clock, sizeof clock, "%H:%M", &local);
	strftime(date, sizeof date, "%a %d %b", &local);
	text_centered(ui->renderer, rect, rect.y + 45, clock, 7, TEXT);
	text_centered(ui->renderer, rect, rect.y + 101, date, 2, MUTED);
	(void)status;
}

static void render_tile(DashboardUi *ui, DashboardCard *card, size_t card_index, SDL_Rect rect) {
	bool active = card->available && card->type == CARD_LIGHT &&
	              !strcmp(card->state, "on");
	Color accent = !card->available ? MUTED : active ? AMBER : BLUE;
	rounded_box(ui->renderer, rect, 18, active ? CARD_HOVER : CARD,
	            active ? AMBER : BORDER);

	if (card->type == CARD_LIGHT) {
		int icon_x = rect.x + rect.w / 2;
		disk(ui->renderer, icon_x, rect.y + 28, 22, accent);
		disk(ui->renderer, icon_x, rect.y + 28, 19, CARD_HOVER);
		draw_bulb(ui, icon_x - 16, rect.y + 14, accent);
		text_centered(ui->renderer, rect, rect.y + 54, display_name(card), 1, TEXT);
		const char *state = !card->available ? "WAIT" : !strcmp(card->state, "on") ? "ON" : "OFF";
		text_centered(ui->renderer, rect, rect.y + 76, state, 2, accent);
		if (card->slider) {
			SDL_Rect toggle = { rect.x + 1, rect.y + 1, rect.w - 2, 79 };
			SDL_Rect rail = { rect.x + 14, rect.y + 91, rect.w - 28, 7 };
			SDL_Rect touch = { rail.x, rail.y - 9, rail.w, rail.h + 18 };
			double fraction = card->brightness >= 0 ? (double)card->brightness / 255.0 :
			                  active ? 1 : 0;
			draw_slider(ui, rail, fraction, active ? AMBER : BLUE);
			add_target(ui, UI_HIT_LIGHT, card_index, toggle);
			add_target(ui, UI_HIT_LIGHT_SLIDER, card_index, touch);
		} else {
			add_target(ui, UI_HIT_LIGHT, card_index, rect);
		}
		return;
	}
	if (card->type == CARD_MEDIA_PLAYER) {
		int icon_x = rect.x + rect.w / 2;
		disk(ui->renderer, icon_x, rect.y + 28, 22, accent);
		disk(ui->renderer, icon_x, rect.y + 28, 19, CARD_HOVER);
		draw_music_note(ui, icon_x - 20, rect.y + 12, accent);
		text_centered(ui->renderer, rect, rect.y + 52, display_name(card), 1, TEXT);
		int volume = card->volume_level >= 0 ? (int)(card->volume_level * 100 + 0.5) : 0;
		char state[24];
		snprintf(state, sizeof state, "%d%%", volume);
		text_centered(ui->renderer, rect, rect.y + 65, state, 1, MUTED);
		if (card->slider) {
			SDL_Rect play = { rect.x + rect.w / 2 - 15, rect.y + 76, 30, 25 };
			SDL_Rect rail = { rect.x + 14, rect.y + 98, rect.w - 28, 6 };
			SDL_Rect touch = { rail.x, rail.y - 8, rail.w, rail.h + 16 };
			render_button(ui, play, ">", accent);
			draw_slider(ui, rail, card->volume_level, BLUE);
			add_target(ui, UI_HIT_MEDIA_PLAY, card_index, play);
			add_target(ui, UI_HIT_MEDIA_SLIDER, card_index, touch);
		} else {
			SDL_Rect minus = { rect.x + 7, rect.y + 80, 31, 27 };
			SDL_Rect play = { rect.x + 44, rect.y + 80, 32, 27 };
			SDL_Rect plus = { rect.x + 82, rect.y + 80, 31, 27 };
			render_button(ui, minus, "-", BLUE);
			render_button(ui, play, ">", accent);
			render_button(ui, plus, "+", BLUE);
			UiHitTarget *target = add_target(ui, UI_HIT_MEDIA_PREVIOUS, card_index, minus);
			if (target)
				target->volume = card->volume_level >= 0 ? card->volume_level - 0.05 : 0.45;
			add_target(ui, UI_HIT_MEDIA_PLAY, card_index, play);
			target = add_target(ui, UI_HIT_MEDIA_NEXT, card_index, plus);
			if (target)
				target->volume = card->volume_level >= 0 ? card->volume_level + 0.05 : 0.55;
		}
		return;
	}
	if (card->type == CARD_NUMBER) {
		text_centered(ui->renderer, rect, rect.y + 18, display_name(card), 1, MUTED);
		char value[48];
		snprintf(value, sizeof value, "%.2g%s", card->value,
		         card->unit[0] ? card->unit : "");
		text_centered(ui->renderer, rect, rect.y + 47, value, 3, TEXT);
		SDL_Rect rail = { rect.x + 14, rect.y + 88, rect.w - 28, 7 };
		SDL_Rect touch = { rail.x, rail.y - 9, rail.w, rail.h + 18 };
		double fraction = (card->value - card->minimum) / (card->maximum - card->minimum);
		draw_slider(ui, rail, fraction, BLUE);
		add_target(ui, UI_HIT_NUMBER_SLIDER, card_index, touch);
		return;
	}
	if (card->type == CARD_SWITCH) {
		bool on = card->available && !strcmp(card->state, "on");
		Color switch_color = !card->available ? MUTED : on ? GREEN : BORDER;
		text_centered(ui->renderer, rect, rect.y + 18, display_name(card), 1, TEXT);
		SDL_Rect track = { rect.x + 28, rect.y + 48, 64, 30 };
		rounded_fill(ui->renderer, track, 15, switch_color);
		disk(ui->renderer, rect.x + (on ? 77 : 43), rect.y + 63, 11, TEXT);
		text_centered(ui->renderer, rect, rect.y + 88, on ? "ON" : "OFF", 2, switch_color);
		add_target(ui, UI_HIT_SWITCH, card_index, rect);
		return;
	}
	if (card->type == CARD_SELECT) {
		text_centered(ui->renderer, rect, rect.y + 17, display_name(card), 1, MUTED);
		text_clipped(ui->renderer, rect.x + 10, rect.y + 54,
		             card->available ? card->state : "WAIT", rect.w - 20, 2, TEXT);
		text_centered(ui->renderer, rect, rect.y + 84, "TAP FOR NEXT", 1, BLUE);
		add_target(ui, UI_HIT_SELECT, card_index, rect);
		return;
	}

	SDL_Rect icon_chip = { rect.x + 12, rect.y + 12, 30, 30 };
	rounded_fill(ui->renderer, icon_chip, 15, CARD_HOVER);
	text_centered(ui->renderer, rect, rect.y + 19, display_name(card), 1, MUTED);
	char value[96];
	snprintf(value, sizeof value, "%s%s%s", card->available ? card->state : "WAIT",
	         card->unit[0] ? " " : "", card->unit);
	int scale = strlen(value) > 7 ? 1 : 3;
	text_centered(ui->renderer, rect, rect.y + 52, value, scale, card->available ? TEXT : MUTED);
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
	if (event->type == SDL_MOUSEBUTTONDOWN && event->button.button == SDL_BUTTON_LEFT) {
		ui->pressed_target = -1;
		for (size_t i = 0; i < ui->target_count; i++) {
			UiHitTarget *target = &ui->targets[i];
			if (contains(&target->rect, event->button.x, event->button.y) &&
			    (target->type == UI_HIT_LIGHT_SLIDER ||
			     target->type == UI_HIT_MEDIA_SLIDER ||
			     target->type == UI_HIT_NUMBER_SLIDER)) {
				ui->pressed_target = (int)i;
				break;
			}
		}
	}
	if (event->type == SDL_MOUSEMOTION &&
	    ui->pressed_target >= 0 && ui->pressed_target < (int)ui->target_count) {
		UiHitTarget *target = &ui->targets[ui->pressed_target];
		double fraction = slider_value(&target->rect, event->motion.x);
		DashboardCard *card = &ui->config->cards[target->card];
		if (target->type == UI_HIT_LIGHT_SLIDER)
			card->brightness = (int)(fraction * 255 + 0.5);
		else if (target->type == UI_HIT_MEDIA_SLIDER)
			card->volume_level = fraction;
		else if (target->type == UI_HIT_NUMBER_SLIDER)
			card->value = card->minimum +
				(card->maximum - card->minimum) * fraction;
		target->volume = fraction;
		ui->dirty = true;
		return true;
	}
	if (event->type == SDL_MOUSEBUTTONUP && event->button.button == SDL_BUTTON_LEFT) {
		if (ui->pressed_target >= 0 && ui->pressed_target < (int)ui->target_count) {
			UiHitTarget *target = &ui->targets[ui->pressed_target];
			DashboardCard *card = &ui->config->cards[target->card];
			double fraction = slider_value(&target->rect, event->button.x);
			if (target->type == UI_HIT_LIGHT_SLIDER)
				ha_light_brightness(ui->ha, card, fraction * 255);
			else if (target->type == UI_HIT_MEDIA_SLIDER)
				ha_media_volume(ui->ha, card, fraction);
			else if (target->type == UI_HIT_NUMBER_SLIDER)
				ha_number_value(ui->ha, card, card->minimum +
					(card->maximum - card->minimum) * fraction);
			ui->pressed_target = -1;
			return true;
		}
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
			case UI_HIT_SWITCH:
				ha_switch_toggle(ui->ha, card);
				break;
			case UI_HIT_SELECT:
				if (card->option_count) {
					size_t next = 0;
					while (next < card->option_count &&
					       strcmp(card->options[next], card->state))
						next++;
					next = (next + 1) % card->option_count;
					ha_select_option(ui->ha, card, card->options[next]);
				}
				break;
			case UI_HIT_LIGHT_SLIDER:
			case UI_HIT_MEDIA_SLIDER:
			case UI_HIT_NUMBER_SLIDER:
			case UI_HIT_NONE:
				break;
			}
			break;
		}
	}
	return true;
}

bool ui_consume_dirty(DashboardUi *ui) {
	bool dirty = ui->dirty;
	ui->dirty = false;
	return dirty;
}

void ui_render(DashboardUi *ui) {
	set_color(ui->renderer, BG);
	SDL_RenderClear(ui->renderer);
	ui->target_count = 0;

	SDL_Rect clock = { 16, 16, 378, 130 };
	render_clock(ui, clock);

	size_t weather_indices[2], weather_count = 0;
	for (size_t i = 0; i < ui->config->card_count; i++)
		if (ui->config->cards[i].type == CARD_WEATHER && weather_count < 2)
			weather_indices[weather_count++] = i;
	SDL_Rect weather_area = { 16, 158, 378, 200 };
	if (!weather_count) {
		panel(ui, weather_area, BLUE);
		text_centered(ui->renderer, weather_area, weather_area.y + 88,
		              "NO WEATHER ENTITY", 2, MUTED);
	} else {
		int height = weather_count == 1 ? 200 : 94;
		for (size_t i = 0; i < weather_count; i++) {
			SDL_Rect weather = { weather_area.x, weather_area.y + (int)i * 106,
			                     weather_area.w, height };
			render_weather(ui, &ui->config->cards[weather_indices[i]], weather);
		}
	}

	SDL_Rect status_panel = { 16, 370, 378, 94 };
	panel(ui, status_panel, ha_has_error(ui->ha) ? RED : GREEN);
	text(ui->renderer, status_panel.x + 18, status_panel.y + 16, "HOME ASSISTANT", 2, TEXT);
	const char *status = ha_status(ui->ha);
	text_clipped(ui->renderer, status_panel.x + 18, status_panel.y + 48, status,
	             status_panel.w - 36, 2, ha_has_error(ui->ha) ? RED :
	             ha_is_ready(ui->ha) ? GREEN : AMBER);

	text(ui->renderer, 410, 18, "HOME CONTROLS", 2, TEXT);
	size_t control_indices[8], control_count = 0;
	for (size_t i = 0; i < ui->config->card_count; i++)
		if (ui->config->cards[i].type != CARD_WEATHER && control_count < 8)
			control_indices[control_count++] = i;
	const int tile_width = 120, tile_height = 110, gap_x = 9, gap_y = 10;
	int column = 0, row = 0;
	for (size_t i = 0; i < control_count; i++) {
		const DashboardCard *card = &ui->config->cards[control_indices[i]];
		int columns = card->slider ? 3 : 1;
		if (column + columns > 3) {
			column = 0;
			row++;
		}
		if (row >= 3)
			break;
		int width = tile_width * columns + gap_x * (columns - 1);
		SDL_Rect tile = { 410 + column * (tile_width + gap_x),
		                  52 + row * (tile_height + gap_y),
		                  width, tile_height };
		render_tile(ui, &ui->config->cards[control_indices[i]],
		            control_indices[i], tile);
		column += columns;
		if (column == 3) {
			column = 0;
			row++;
		}
	}
	if (!control_count) {
		SDL_Rect empty = { 410, 52, 378, 230 };
		panel(ui, empty, BLUE);
		text_centered(ui->renderer, empty, empty.y + 103, "NO CONTROLS", 3, MUTED);
	}
	SDL_RenderPresent(ui->renderer);
}
