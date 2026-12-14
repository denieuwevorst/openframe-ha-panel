#include "config.h"
#include "json.h"
#include "model.h"
#include "protocol.h"

#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void test_json_parser(void) {
	char error[128];
	Json *root = json_parse(
		"{\"name\":\"Hall \\\"lamp\\\"\",\"value\":12.5,\"items\":[true,false,null],"
		"\"emoji\":\"\\ud83d\\ude00\"}", error, sizeof error);
	assert(root);
	assert(!strcmp(json_string(json_object_get(root, "name")), "Hall \"lamp\""));
	assert(json_number(json_object_get(root, "value"), 0) == 12.5);
	assert(root->as.object.count == 4);
	const Json *items = json_object_get(root, "items");
	assert(items && items->type == JSON_ARRAY && items->as.array.count == 3);
	assert(json_boolean(items->as.array.items[0], false));
	json_free(root);
	assert(!json_parse("{\"broken\":}", error, sizeof error));
	assert(error[0]);
	assert(!json_parse("{} trailing", error, sizeof error));
	char deeply_nested[150];
	memset(deeply_nested, '[', 70);
	deeply_nested[70] = '0';
	memset(deeply_nested + 71, ']', 70);
	deeply_nested[141] = '\0';
	assert(!json_parse(deeply_nested, error, sizeof error));
}

static void test_json_encoding(void) {
	char encoded[128];
	const char *source = "a\"b\\c\n";
	size_t length = json_append_escaped(encoded, sizeof encoded, source);
	assert(length == strlen(encoded));
	assert(!strcmp(encoded, "a\\\"b\\\\c\\n"));
}

static DashboardConfig load_config(const char *path) {
	DashboardConfig config;
	char error[256];
	assert(config_load(path, &config, error, sizeof error));
	assert(config.card_count == 4);
	assert(config_find_card(&config, "light.living_room"));
	assert(config_find_card(&config, "number.zonepro_zone1_volume"));
	assert(!strcmp(card_type_name(config.cards[0].type), "weather"));
	return config;
}

static void test_protocol_and_model(DashboardConfig *config) {
	char output[512];
	size_t length = protocol_auth(output, sizeof output, "secret\"value");
	assert(length && length < sizeof output);
	assert(!strcmp(output, "{\"type\":\"auth\",\"access_token\":\"secret\\\"value\"}"));
	assert(protocol_subscribe_states(output, sizeof output, 2) > 0);
	assert(strstr(output, "\"event_type\":\"state_changed\""));
	assert(protocol_call_service(output, sizeof output, 3, "media_player", "volume_set",
	                             "media_player.living_room", "volume_level", 0.35) > 0);
	assert(strstr(output, "\"volume_level\":0.350"));
	assert(protocol_call_service_string(output, sizeof output, 4, "select",
		"select_option", "select.zonepro_zone1_input", "option", "Optical") > 0);
	assert(strstr(output, "\"option\":\"Optical\""));

	char notice[128];
	const char *initial =
		"{\"id\":7,\"type\":\"result\",\"success\":true,\"result\":["
		"{\"entity_id\":\"weather.home\",\"state\":\"sunny\",\"attributes\":"
		"{\"friendly_name\":\"Outside\",\"temperature\":18.4,\"humidity\":62}},"
		"{\"entity_id\":\"light.living_room\",\"state\":\"on\",\"attributes\":"
		"{\"friendly_name\":\"Kitchen\",\"brightness\":180}},"
		"{\"entity_id\":\"media_player.living_room\",\"state\":\"playing\",\"attributes\":"
		"{\"media_title\":\"News\",\"media_artist\":\"Studio\",\"volume_level\":0.4}},"
		"{\"entity_id\":\"sensor.living_room_temperature\",\"state\":\"21\",\"attributes\":"
		"{\"min\":-10,\"max\":40,\"step\":0.5}}]}";
	assert(protocol_decode(initial, config, 7, 6, notice, sizeof notice) == PROTOCOL_STATE_UPDATE);
	DashboardCard *weather = config_find_card_mutable(config, "weather.home");
	DashboardCard *light = config_find_card_mutable(config, "light.living_room");
	DashboardCard *media = config_find_card_mutable(config, "media_player.living_room");
	assert(weather && weather->available && weather->humidity == 62);
	assert(light && light->brightness == 180 && !strcmp(light->state, "on"));
	assert(media && !strcmp(media->detail, "News - Studio"));
	DashboardCard previous = *media;
	snprintf(media->volume_entity, sizeof media->volume_entity, "%s",
	         "number.zonepro_zone1_volume");
	const char *linked_volume =
		"{\"entity_id\":\"number.zonepro_zone1_volume\",\"state\":\"42\",\"attributes\":"
		"{\"min\":0,\"max\":100,\"step\":1}}";
	Json *linked = json_parse(linked_volume, notice, sizeof notice);
	assert(linked && model_apply_state(config, linked, true));
	json_free(linked);
	assert(media->volume_level > 0.41 && media->volume_level < 0.43);
	*media = previous;

	const char *event =
		"{\"id\":8,\"type\":\"event\",\"event\":{\"event_type\":\"state_changed\","
		"\"data\":{\"new_state\":{\"entity_id\":\"light.living_room\",\"state\":\"off\","
		"\"attributes\":{\"friendly_name\":\"Kitchen\"}}}}}";
	assert(protocol_decode(event, config, 7, 6, notice, sizeof notice) == PROTOCOL_STATE_UPDATE);
	assert(!strcmp(light->state, "off"));
	const char *stale_snapshot =
		"{\"id\":7,\"type\":\"result\",\"success\":true,\"result\":["
		"{\"entity_id\":\"light.living_room\",\"state\":\"on\",\"attributes\":{}}]}";
	assert(protocol_decode(stale_snapshot, config, 7, 6, notice, sizeof notice) ==
	       PROTOCOL_STATE_UPDATE);
	assert(!strcmp(light->state, "off"));
	const char *removed =
		"{\"type\":\"event\",\"event\":{\"data\":{\"old_state\":"
		"{\"entity_id\":\"light.living_room\",\"state\":\"off\",\"attributes\":{}},"
		"\"new_state\":null}}}";
	assert(protocol_decode(removed, config, 7, 6, notice, sizeof notice) ==
	       PROTOCOL_STATE_UPDATE);
	assert(!light->available && !strcmp(light->state, "unavailable"));
	assert(protocol_decode("{\"type\":\"auth_required\"}", config, 7, 6,
	                       notice, sizeof notice) ==
	       PROTOCOL_AUTH_REQUIRED);
	assert(protocol_decode("{\"type\":\"auth_ok\",\"ha_version\":\"2026.12.0\"}",
	                       config, 7, 6, notice, sizeof notice) == PROTOCOL_AUTH_OK);
	assert(protocol_decode("{\"type\":\"result\",\"id\":6,\"success\":true,\"result\":9}",
	                       config, 7, 6, notice, sizeof notice) == PROTOCOL_SUBSCRIPTION_OK);
	assert(protocol_decode("{\"type\":\"pong\",\"id\":8}", config, 7, 6,
	                       notice, sizeof notice) == PROTOCOL_PONG);
	assert(protocol_decode("{\"type\":\"result\",\"id\":3,\"success\":false,"
	                       "\"error\":{\"message\":\"no service\"}}",
	                       config, 7, 6, notice, sizeof notice) == PROTOCOL_SERVER_ERROR);
	assert(!strcmp(notice, "no service"));
	assert(protocol_decode("{bad json", config, 7, 6, notice, sizeof notice) ==
	       PROTOCOL_SERVER_ERROR);
	assert(notice[0]);
}

int main(int argc, char **argv) {
	assert(argc == 2);
	test_json_parser();
	test_json_encoding();
	DashboardConfig config = load_config(argv[1]);
	test_protocol_and_model(&config);
	puts("core tests passed");
	return 0;
}
