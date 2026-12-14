#include "model.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void copy_value(char *output, size_t output_size, const char *value) {
	snprintf(output, output_size, "%s", value ? value : "");
}

bool model_apply_state(DashboardConfig *config, const Json *state, bool live_update) {
	const char *entity = json_string(json_object_get(state, "entity_id"));
	DashboardCard *card = config_find_card_mutable(config, entity);
	bool linked_updated = false;
	if (entity) {
		for (size_t i = 0; i < config->card_count; i++) {
			DashboardCard *linked = &config->cards[i];
			if (!linked->volume_entity[0] || strcmp(linked->volume_entity, entity))
				continue;
			if (!live_update && linked->live_update_seen)
				continue;
			const Json *attributes = json_object_get(state, "attributes");
			linked->volume_minimum = json_number(json_object_get(attributes, "min"), 0);
			linked->volume_maximum = json_number(json_object_get(attributes, "max"), 100);
			const char *state_text = json_string(json_object_get(state, "state"));
			char *end = NULL;
			double value = state_text ? strtod(state_text, &end) : 0;
			if (!state_text || end == state_text || *end ||
			    linked->volume_maximum <= linked->volume_minimum)
				continue;
			linked->volume_level = (value - linked->volume_minimum) /
				(linked->volume_maximum - linked->volume_minimum);
			linked->volume_level = linked->volume_level < 0 ? 0 :
			                     linked->volume_level > 1 ? 1 : linked->volume_level;
			linked->available = true;
			linked->live_update_seen = true;
			linked_updated = true;
		}
	}
	if (!card)
		return linked_updated;
	if (!live_update && card->live_update_seen)
		return true;
	if (live_update)
		card->live_update_seen = true;
	const char *state_text = json_string(json_object_get(state, "state"));
	copy_value(card->state, sizeof card->state, state_text);
	card->available = state_text && strcmp(state_text, "unavailable") && strcmp(state_text, "unknown");
	const Json *attributes = json_object_get(state, "attributes");
	copy_value(card->friendly_name, sizeof card->friendly_name,
	           json_string(json_object_get(attributes, "friendly_name")));
	if (card->type == CARD_WEATHER) {
		card->temperature = json_number(json_object_get(attributes, "temperature"), -9999.0);
		const char *temperature_unit = json_string(json_object_get(attributes, "temperature_unit"));
		if (temperature_unit) {
			const char *fallback = strchr(temperature_unit, 'C') ? "C" :
			                       strchr(temperature_unit, 'F') ? "F" : "";
			snprintf(card->temperature_unit, sizeof card->temperature_unit, "%s", fallback);
		}
		double humidity = json_number(json_object_get(attributes, "humidity"), -1.0);
		card->humidity = humidity >= 0 ? (int)round(humidity) : -1;
		const char *condition = json_string(json_object_get(attributes, "condition"));
		const char *description = condition ? condition : state_text;
		snprintf(card->detail, sizeof card->detail, "%s", description ? description : "");
	} else if (card->type == CARD_LIGHT) {
		card->brightness = (int)json_number(json_object_get(attributes, "brightness"), -1.0);
	} else if (card->type == CARD_MEDIA_PLAYER) {
		if (!card->volume_entity[0])
			card->volume_level = json_number(json_object_get(attributes, "volume_level"), -1.0);
		if (card->volume_level > 1)
			card->volume_level = 1;
		card->muted = json_boolean(json_object_get(attributes, "is_volume_muted"), false);
		const char *title = json_string(json_object_get(attributes, "media_title"));
		const char *artist = json_string(json_object_get(attributes, "media_artist"));
		if (title && artist)
			snprintf(card->detail, sizeof card->detail, "%s - %s", title, artist);
		else
			copy_value(card->detail, sizeof card->detail, title ? title : artist);
	} else if (card->type == CARD_NUMBER) {
		char *end = NULL;
		card->value = state_text ? strtod(state_text, &end) : 0;
		if (!state_text || end == state_text || *end)
			card->value = 0;
		card->minimum = json_number(json_object_get(attributes, "min"), 0);
		card->maximum = json_number(json_object_get(attributes, "max"), 100);
		card->step = json_number(json_object_get(attributes, "step"), 1);
		if (card->maximum <= card->minimum)
			card->maximum = card->minimum + 1;
	} else if (card->type == CARD_SELECT) {
		const Json *options = json_object_get(attributes, "options");
		card->option_count = 0;
		if (options && options->type == JSON_ARRAY) {
			for (size_t i = 0; i < options->as.array.count &&
			                    card->option_count < 8; i++) {
				const char *option = json_string(options->as.array.items[i]);
				if (!option)
					continue;
				snprintf(card->options[card->option_count++], 64, "%s", option);
			}
		}
	}
	return true;
}
