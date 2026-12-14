#include "config.h"
#include "json.h"

#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

static bool set_error(char *error, size_t size, const char *message) {
	if (error && size)
		snprintf(error, size, "%s", message);
	return false;
}

static bool copy_text(const Json *value, char *output, size_t size, const char *name,
		char *error, size_t error_size) {
	const char *text = json_string(value);
	if (!text || !text[0] || strlen(text) >= size) {
		char message[160];
		snprintf(message, sizeof message, "%s must be a non-empty string of at most %zu bytes",
		         name, size - 1);
		return set_error(error, error_size, message);
	}
	snprintf(output, size, "%s", text);
	return true;
}

static bool valid_entity_id(const char *entity) {
	const char *dot = strchr(entity, '.');
	if (!dot || dot == entity || !dot[1] || strchr(dot + 1, '.'))
		return false;
	for (const unsigned char *p = (const unsigned char *)entity; *p; p++) {
		if (!((*p >= 'a' && *p <= 'z') || (*p >= '0' && *p <= '9') ||
		      *p == '_' || *p == '.' || *p == '-'))
			return false;
	}
	return true;
}

static bool parse_url(const char *url) {
	const char *p;
	if (!strncmp(url, "ws://", 5))
		p = url + 5;
	else if (!strncmp(url, "wss://", 6))
		p = url + 6;
	else
		return false;
	const char *path = strchr(p, '/');
	size_t authority_length = path ? (size_t)(path - p) : strlen(p);
	return authority_length > 0 && authority_length < 300 && (path == NULL || *path == '/');
}

static bool resolve_relative(const char *config_path, char *path, size_t size) {
	if (path[0] == '/')
		return true;
	char combined[1024];
	const char *slash = strrchr(config_path, '/');
	int length;
	if (slash)
		length = snprintf(combined, sizeof combined, "%.*s/%s",
		                  (int)(slash - config_path), config_path, path);
	else
		length = snprintf(combined, sizeof combined, "%s", path);
	if (length < 0 || (size_t)length >= sizeof combined || (size_t)length >= size)
		return false;
	memcpy(path, combined, size < (size_t)length + 1 ? size : (size_t)length + 1);
	path[size - 1] = '\0';
	return true;
}

static bool parse_card(const Json *value, DashboardCard *card, char *error, size_t error_size) {
	if (!value || value->type != JSON_OBJECT)
		return set_error(error, error_size, "each cards entry must be an object");
	const char *type = json_string(json_object_get(value, "type"));
	if (!type)
		return set_error(error, error_size, "card type is required");
	if (!strcmp(type, "weather"))
		card->type = CARD_WEATHER;
	else if (!strcmp(type, "light"))
		card->type = CARD_LIGHT;
	else if (!strcmp(type, "media_player"))
		card->type = CARD_MEDIA_PLAYER;
	else if (!strcmp(type, "info"))
		card->type = CARD_INFO;
	else if (!strcmp(type, "number"))
		card->type = CARD_NUMBER;
	else if (!strcmp(type, "switch"))
		card->type = CARD_SWITCH;
	else if (!strcmp(type, "select"))
		card->type = CARD_SELECT;
	else
		return set_error(error, error_size,
		                 "card type must be weather, light, media_player, info, number, switch, or select");
	if (!copy_text(json_object_get(value, "entity"), card->entity, sizeof card->entity,
	               "card entity", error, error_size))
		return false;
	if (!valid_entity_id(card->entity))
		return set_error(error, error_size, "card entity must be a valid Home Assistant entity_id");
	const char *volume_entity = json_string(json_object_get(value, "volume_entity"));
	if (volume_entity) {
		if (card->type != CARD_MEDIA_PLAYER || strncmp(volume_entity, "number.", 7))
			return set_error(error, error_size,
			                 "volume_entity is valid only for media_player cards and must be a number entity");
		if (strlen(volume_entity) >= sizeof card->volume_entity)
			return set_error(error, error_size, "volume_entity is too long");
		snprintf(card->volume_entity, sizeof card->volume_entity, "%s", volume_entity);
		card->slider = true;
		card->volume_minimum = 0;
		card->volume_maximum = 100;
	}
	if ((card->type == CARD_WEATHER && strncmp(card->entity, "weather.", 8)) ||
	    (card->type == CARD_LIGHT && strncmp(card->entity, "light.", 6)) ||
	    (card->type == CARD_MEDIA_PLAYER && strncmp(card->entity, "media_player.", 13)) ||
	    (card->type == CARD_NUMBER && strncmp(card->entity, "number.", 7)) ||
	    (card->type == CARD_SWITCH && strncmp(card->entity, "switch.", 7)) ||
	    (card->type == CARD_SELECT && strncmp(card->entity, "select.", 7)))
		return set_error(error, error_size,
		                 "weather, light, media_player, number, switch, and select cards need matching entity domains");
	const char *label = json_string(json_object_get(value, "label"));
	if (label && strlen(label) >= sizeof card->label)
		return set_error(error, error_size, "card label is too long");
	snprintf(card->label, sizeof card->label, "%s", label ? label : card->entity);
	const char *unit = json_string(json_object_get(value, "unit"));
	if (unit) {
		if (strlen(unit) >= sizeof card->unit)
			return set_error(error, error_size, "card unit is too long");
		snprintf(card->unit, sizeof card->unit, "%s", unit);
	}
	const char *control = json_string(json_object_get(value, "control"));
	if (control && strcmp(control, "slider") && strcmp(control, "buttons")) {
		return set_error(error, error_size, "card control must be slider or buttons");
	}
	card->slider = card->volume_entity[0] || (card->type == CARD_NUMBER) ||
		(control && !strcmp(control, "slider"));
	card->configured = true;
	return true;
}

static char *read_file(const char *path, char *error, size_t error_size) {
	FILE *file = fopen(path, "rb");
	if (!file) {
		char message[256];
		snprintf(message, sizeof message, "cannot open %s", path);
		set_error(error, error_size, message);
		return NULL;
	}
	if (fseek(file, 0, SEEK_END) != 0) {
		fclose(file);
		set_error(error, error_size, "cannot seek configuration file");
		return NULL;
	}
	long length = ftell(file);
	if (length < 1 || length > 1024 * 1024) {
		fclose(file);
		set_error(error, error_size, "configuration must be between 1 byte and 1 MiB");
		return NULL;
	}
	rewind(file);
	char *text = malloc((size_t)length + 1);
	if (!text) {
		fclose(file);
		set_error(error, error_size, "out of memory reading configuration");
		return NULL;
	}
	size_t read = fread(text, 1, (size_t)length, file);
	fclose(file);
	if (read != (size_t)length) {
		free(text);
		set_error(error, error_size, "short read from configuration");
		return NULL;
	}
	text[length] = '\0';
	return text;
}

bool config_load(const char *path, DashboardConfig *config, char *error, size_t error_size) {
	if (!path || !config)
		return set_error(error, error_size, "configuration path and output are required");
	memset(config, 0, sizeof *config);
	config->reconnect_seconds = 5;
	char *text = read_file(path, error, error_size);
	if (!text)
		return false;
	Json *root = json_parse(text, error, error_size);
	free(text);
	if (!root)
		return false;
	bool ok = false;
	do {
		if (!copy_text(json_object_get(root, "url"), config->url, sizeof config->url,
		               "url", error, error_size))
			break;
		if (!parse_url(config->url)) {
			set_error(error, error_size, "url must start with ws:// or wss:// and include a host");
			break;
		}
		if (!copy_text(json_object_get(root, "token_file"), config->token_file,
		               sizeof config->token_file, "token_file", error, error_size))
			break;
		if (strlen(path) >= sizeof config->config_file) {
			set_error(error, error_size, "configuration path is too long");
			break;
		}
		snprintf(config->config_file, sizeof config->config_file, "%s", path);
		if (!resolve_relative(config->config_file, config->token_file, sizeof config->token_file)) {
			set_error(error, error_size, "resolved token_file path is too long");
			break;
		}
		const Json *cards = json_object_get(root, "cards");
		if (!cards || cards->type != JSON_ARRAY || cards->as.array.count < 1 ||
		    cards->as.array.count > OFHA_MAX_CARDS) {
			set_error(error, error_size, "cards must be an array containing 1 to 16 entries");
			break;
		}
		for (size_t i = 0; i < cards->as.array.count; i++) {
			if (!parse_card(cards->as.array.items[i], &config->cards[i], error, error_size))
				goto done;
			for (size_t previous = 0; previous < i; previous++) {
				if (!strcmp(config->cards[previous].entity, config->cards[i].entity)) {
					set_error(error, error_size, "an entity_id may appear only once");
					goto done;
				}
			}
		}
		config->card_count = cards->as.array.count;
		size_t weather_count = 0, control_slots = 0, media_count = 0;
		for (size_t i = 0; i < config->card_count; i++) {
			switch (config->cards[i].type) {
			case CARD_WEATHER: weather_count++; break;
			case CARD_LIGHT:
				control_slots += config->cards[i].slider ? 3 : 1;
				break;
			case CARD_INFO:
			case CARD_NUMBER:
			case CARD_SWITCH:
			case CARD_SELECT:
				control_slots += config->cards[i].slider ? 3 : 1;
				break;
			case CARD_MEDIA_PLAYER:
				media_count++;
				control_slots += config->cards[i].slider ? 3 : 1;
				break;
			}
		}
		if (weather_count > 2 || control_slots > 9 ||
		    media_count > 1) {
			set_error(error, error_size,
			          "layout supports at most 2 weather cards, 9 control tiles, and 1 media_player card");
			goto done;
		}
		ok = true;
	} while (0);
done:
	json_free(root);
	return ok;
}

const DashboardCard *config_find_card(const DashboardConfig *config, const char *entity) {
	if (!config || !entity)
		return NULL;
	for (size_t i = 0; i < config->card_count; i++)
		if (!strcmp(config->cards[i].entity, entity))
			return &config->cards[i];
	return NULL;
}

DashboardCard *config_find_card_mutable(DashboardConfig *config, const char *entity) {
	if (!config || !entity)
		return NULL;
	for (size_t i = 0; i < config->card_count; i++)
		if (!strcmp(config->cards[i].entity, entity))
			return &config->cards[i];
	return NULL;
}

const char *card_type_name(CardType type) {
	switch (type) {
	case CARD_WEATHER: return "weather";
	case CARD_LIGHT: return "light";
	case CARD_MEDIA_PLAYER: return "media_player";
	case CARD_INFO: return "info";
	case CARD_NUMBER: return "number";
	case CARD_SWITCH: return "switch";
	case CARD_SELECT: return "select";
	}
	return "unknown";
}
