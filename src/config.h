#ifndef OFHA_CONFIG_H
#define OFHA_CONFIG_H

#include <stdbool.h>
#include <stddef.h>

#define OFHA_MAX_CARDS 16

typedef enum {
	CARD_WEATHER,
	CARD_LIGHT,
	CARD_MEDIA_PLAYER,
	CARD_INFO,
	CARD_NUMBER,
	CARD_SWITCH,
	CARD_SELECT
} CardType;

typedef struct {
	CardType type;
	char entity[128];
	char volume_entity[128];
	char label[64];
	char unit[16];
	bool slider;
	bool configured;
	bool available;
	char state[64];
	char friendly_name[128];
	char detail[128];
	double temperature;
	char temperature_unit[8];
	double volume_level;
	double volume_minimum;
	double volume_maximum;
	double value;
	double minimum;
	double maximum;
	double step;
	char options[8][64];
	size_t option_count;
	int brightness;
	int humidity;
	bool muted;
	bool live_update_seen;
} DashboardCard;

typedef struct {
	char url[512];
	char token_file[512];
	char config_file[512];
	int reconnect_seconds;
	size_t card_count;
	DashboardCard cards[OFHA_MAX_CARDS];
} DashboardConfig;

bool config_load(const char *path, DashboardConfig *config, char *error, size_t error_size);
const DashboardCard *config_find_card(const DashboardConfig *config, const char *entity);
DashboardCard *config_find_card_mutable(DashboardConfig *config, const char *entity);
const char *card_type_name(CardType type);

#endif
