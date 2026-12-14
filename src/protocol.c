#include "protocol.h"
#include "model.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void noticef(char *notice, size_t size, const char *text) {
	if (notice && size)
		snprintf(notice, size, "%s", text);
}

ProtocolEvent protocol_decode(const char *message, DashboardConfig *config,
                              int states_result_id, int subscription_result_id,
                              char *notice, size_t notice_size) {
	if (notice && notice_size)
		notice[0] = '\0';
	char error[160];
	Json *root = json_parse(message, error, sizeof error);
	if (!root) {
		noticef(notice, notice_size, error);
		return PROTOCOL_SERVER_ERROR;
	}
	const char *type = json_string(json_object_get(root, "type"));
	ProtocolEvent event = PROTOCOL_NONE;
	if (type && !strcmp(type, "auth_required")) {
		event = PROTOCOL_AUTH_REQUIRED;
	} else if (type && !strcmp(type, "auth_ok")) {
		event = PROTOCOL_AUTH_OK;
	} else if (type && !strcmp(type, "pong")) {
		event = PROTOCOL_PONG;
	} else if (type && !strcmp(type, "auth_invalid")) {
		const char *message_text = json_string(json_object_get(root, "message"));
		noticef(notice, notice_size, message_text ? message_text : "Home Assistant rejected the token");
		event = PROTOCOL_AUTH_INVALID;
	} else if (type && !strcmp(type, "event")) {
		const Json *event_data = json_object_get(json_object_get(root, "event"), "data");
		const Json *new_state = json_object_get(event_data, "new_state");
		if (new_state && new_state->type == JSON_OBJECT &&
		    model_apply_state(config, new_state, true)) {
			event = PROTOCOL_STATE_UPDATE;
		} else if (new_state && new_state->type == JSON_NULL) {
			const char *entity = json_string(json_object_get(
				json_object_get(event_data, "old_state"), "entity_id"));
			DashboardCard *card = config_find_card_mutable(config, entity);
			if (card) {
				snprintf(card->state, sizeof card->state, "unavailable");
				card->available = false;
				card->detail[0] = '\0';
				card->live_update_seen = true;
				event = PROTOCOL_STATE_UPDATE;
			}
		}
	} else if (type && !strcmp(type, "result")) {
		int id = (int)json_number(json_object_get(root, "id"), -1);
		bool success = json_boolean(json_object_get(root, "success"), false);
		if (!success) {
			const Json *result_error = json_object_get(root, "error");
			const char *text = json_string(json_object_get(result_error, "message"));
			noticef(notice, notice_size, text ? text : "Home Assistant command failed");
			event = PROTOCOL_SERVER_ERROR;
		} else if (id == subscription_result_id) {
			event = PROTOCOL_SUBSCRIPTION_OK;
		} else if (id == states_result_id) {
			const Json *result = json_object_get(root, "result");
			if (result && result->type == JSON_ARRAY) {
				for (size_t i = 0; i < result->as.array.count; i++)
					(void)model_apply_state(config, result->as.array.items[i], false);
				event = PROTOCOL_STATE_UPDATE;
			} else {
				event = PROTOCOL_COMMAND_OK;
			}
		} else {
			event = PROTOCOL_COMMAND_OK;
		}
	}
	json_free(root);
	return event;
}

static size_t format_message(char *output, size_t size, const char *format, ...) {
	va_list args;
	va_start(args, format);
	int length = vsnprintf(output, size, format, args);
	va_end(args);
	return length < 0 ? 0 : (size_t)length;
}

size_t protocol_auth(char *output, size_t size, const char *token) {
	char escaped[1024];
	size_t escaped_size = json_append_escaped(escaped, sizeof escaped, token);
	if (escaped_size >= sizeof escaped)
		return 0;
	return format_message(output, size, "{\"type\":\"auth\",\"access_token\":\"%s\"}", escaped);
}

size_t protocol_get_states(char *output, size_t size, int id) {
	return format_message(output, size, "{\"id\":%d,\"type\":\"get_states\"}", id);
}

size_t protocol_subscribe_states(char *output, size_t size, int id) {
	return format_message(output, size,
		"{\"id\":%d,\"type\":\"subscribe_events\",\"event_type\":\"state_changed\"}", id);
}

size_t protocol_ping(char *output, size_t size, int id) {
	return format_message(output, size, "{\"id\":%d,\"type\":\"ping\"}", id);
}

size_t protocol_call_service(char *output, size_t size, int id, const char *domain,
                             const char *service, const char *entity,
                             const char *numeric_field, double numeric_value) {
	char domain_json[128], service_json[128], entity_json[256];
	if (json_append_escaped(domain_json, sizeof domain_json, domain) >= sizeof domain_json ||
	    json_append_escaped(service_json, sizeof service_json, service) >= sizeof service_json ||
	    json_append_escaped(entity_json, sizeof entity_json, entity) >= sizeof entity_json)
		return 0;
	if (numeric_field) {
		char field_json[64];
		if (json_append_escaped(field_json, sizeof field_json, numeric_field) >= sizeof field_json)
			return 0;
		return format_message(output, size,
			"{\"id\":%d,\"type\":\"call_service\",\"domain\":\"%s\",\"service\":\"%s\","
			"\"target\":{\"entity_id\":\"%s\"},\"service_data\":{\"%s\":%.3f}}",
			id, domain_json, service_json, entity_json, field_json, numeric_value);
	}
	return format_message(output, size,
		"{\"id\":%d,\"type\":\"call_service\",\"domain\":\"%s\",\"service\":\"%s\","
		"\"target\":{\"entity_id\":\"%s\"}}",
		id, domain_json, service_json, entity_json);
}

size_t protocol_call_service_string(char *output, size_t size, int id,
                                    const char *domain, const char *service,
                                    const char *entity, const char *field,
                                    const char *value) {
	char domain_json[128], service_json[128], entity_json[256];
	char field_json[64], value_json[128];
	if (json_append_escaped(domain_json, sizeof domain_json, domain) >= sizeof domain_json ||
	    json_append_escaped(service_json, sizeof service_json, service) >= sizeof service_json ||
	    json_append_escaped(entity_json, sizeof entity_json, entity) >= sizeof entity_json ||
	    json_append_escaped(field_json, sizeof field_json, field) >= sizeof field_json ||
	    json_append_escaped(value_json, sizeof value_json, value) >= sizeof value_json)
		return 0;
	return format_message(output, size,
		"{\"id\":%d,\"type\":\"call_service\",\"domain\":\"%s\",\"service\":\"%s\","
		"\"target\":{\"entity_id\":\"%s\"},\"service_data\":{\"%s\":\"%s\"}}",
		id, domain_json, service_json, entity_json, field_json, value_json);
}
