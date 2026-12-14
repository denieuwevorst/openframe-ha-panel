#define _POSIX_C_SOURCE 200809L
#include "ha.h"
#include "protocol.h"

#include <libwebsockets.h>

#include <errno.h>
#include <fcntl.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static uint64_t monotonic_ms(void) {
	struct timespec now;
	clock_gettime(CLOCK_MONOTONIC, &now);
	return (uint64_t)now.tv_sec * 1000 + (uint64_t)now.tv_nsec / 1000000;
}

static void set_status(HaClient *client, const char *status) {
	snprintf(client->status, sizeof client->status, "%s", status);
	client->dirty = true;
}

static void set_error(HaClient *client, const char *format, ...) {
	va_list arguments;
	va_start(arguments, format);
	vsnprintf(client->last_error, sizeof client->last_error, format, arguments);
	va_end(arguments);
	fprintf(stderr, "%s\n", client->last_error);
	fflush(stderr);
	client->dirty = true;
}

static bool parse_websocket_url(HaClient *client, char *error, size_t error_size) {
	const char *url = client->config->url;
	const char *authority;
	if (!strncmp(url, "ws://", 5)) {
		authority = url + 5;
		client->port = 80;
	} else if (!strncmp(url, "wss://", 6)) {
		authority = url + 6;
		client->secure = true;
		client->port = 443;
	} else {
		snprintf(error, error_size, "WebSocket URL must start with ws:// or wss://");
		return false;
	}
	const char *slash = strchr(authority, '/');
	size_t authority_length = slash ? (size_t)(slash - authority) : strlen(authority);
	if (authority_length == 0 || authority_length >= sizeof client->host ||
	    strchr(authority, '@')) {
		snprintf(error, error_size, "WebSocket URL has an invalid host");
		return false;
	}
	char endpoint[sizeof client->host + 8];
	memcpy(endpoint, authority, authority_length);
	endpoint[authority_length] = '\0';
	const char *port_text = NULL;
	if (endpoint[0] == '[') {
		char *close = strchr(endpoint, ']');
		if (!close || (close[1] && close[1] != ':')) {
			snprintf(error, error_size, "WebSocket URL has an invalid IPv6 host");
			return false;
		}
		if (close[1] == ':')
			port_text = close + 2;
		*close = '\0';
		snprintf(client->host, sizeof client->host, "%.*s",
		         (int)sizeof(client->host) - 1, endpoint + 1);
	} else {
		char *colon = strrchr(endpoint, ':');
		if (colon) {
			if (strchr(endpoint, ':') != colon) {
				snprintf(error, error_size, "IPv6 hosts in the WebSocket URL must be bracketed");
				return false;
			}
			*colon = '\0';
			port_text = colon + 1;
		}
		snprintf(client->host, sizeof client->host, "%.*s",
		         (int)sizeof(client->host) - 1, endpoint);
	}
	if (port_text) {
		char *end;
		long port = strtol(port_text, &end, 10);
		if (!port_text[0] || *end || port < 1 || port > 65535) {
			snprintf(error, error_size, "WebSocket URL has an invalid port");
			return false;
		}
		client->port = (int)port;
	}
	if (!client->host[0]) {
		snprintf(error, error_size, "WebSocket URL has no host");
		return false;
	}
	const char *path = slash ? slash : "/";
	if (strlen(path) >= sizeof client->path) {
		snprintf(error, error_size, "WebSocket URL path is too long");
		return false;
	}
	snprintf(client->path, sizeof client->path, "%s", path);
	return true;
}

static bool read_token(HaClient *client) {
#ifndef O_CLOEXEC
#define O_CLOEXEC 0
#endif
	int fd = open(client->config->token_file, O_RDONLY | O_CLOEXEC);
	if (fd < 0) {
		set_error(client, "Cannot open token file: %s", strerror(errno));
		return false;
	}
	struct stat info;
	if (fstat(fd, &info) < 0 || !S_ISREG(info.st_mode)) {
		close(fd);
		set_error(client, "Token path is not a regular file: %s", client->config->token_file);
		return false;
	}
	if ((info.st_mode & 0077) != 0) {
		close(fd);
		set_error(client, "Token file permissions expose it: %s", "use mode 0600");
		return false;
	}
	ssize_t count = 0;
	for (;;) {
		ssize_t part = read(fd, client->token + count, sizeof client->token - 1 - (size_t)count);
		if (part > 0) {
			count += part;
			continue;
		}
		if (part < 0 && errno == EINTR)
			continue;
		if (part < 0) {
			int saved_errno = errno;
			close(fd);
			set_error(client, "Cannot read token file: %s", strerror(saved_errno));
			return false;
		}
		break;
	}
	close(fd);
	if (count <= 0 || count >= (ssize_t)sizeof client->token - 1) {
		set_error(client, "Token file is empty or too large: %s", client->config->token_file);
		return false;
	}
	client->token[count] = '\0';
	while (count > 0 && (client->token[count - 1] == '\n' ||
	                     client->token[count - 1] == '\r' || client->token[count - 1] == ' '))
		client->token[--count] = '\0';
	if (!count) {
		set_error(client, "Token file is empty: %s", client->config->token_file);
		return false;
	}
	return true;
}

static bool queue_message(HaClient *client, const char *message, size_t length) {
	if (!length || length >= sizeof client->outgoing[0].message) {
		set_error(client, "Outgoing Home Assistant message is invalid: %s", "too large");
		return false;
	}
	if (client->outgoing_count == HA_OUTGOING_CAPACITY) {
		set_error(client, "Home Assistant command queue is full: %s", "try again");
		return false;
	}
	HaOutgoing *outgoing = &client->outgoing[client->outgoing_count++];
	memcpy(outgoing->message, message, length);
	outgoing->message[length] = '\0';
	outgoing->length = length;
	if (client->socket)
		lws_callback_on_writable(client->socket);
	client->dirty = true;
	return true;
}

static bool enqueue_auth(HaClient *client) {
	char message[4500];
	size_t length = protocol_auth(message, sizeof message, client->token);
	return length < sizeof message && queue_message(client, message, length);
}

static bool enqueue_subscription(HaClient *client) {
	char message[256];
	for (size_t i = 0; i < client->config->card_count; i++)
		client->config->cards[i].live_update_seen = false;
	client->subscription_result_id = client->next_id++;
	size_t length = protocol_subscribe_states(message, sizeof message,
	                                          client->subscription_result_id);
	return length && queue_message(client, message, length);
}

static bool enqueue_initial_states(HaClient *client) {
	char message[256];
	client->states_result_id = client->next_id++;
	size_t length = protocol_get_states(message, sizeof message, client->states_result_id);
	return length && queue_message(client, message, length);
}

static bool enqueue_ping(HaClient *client) {
	char message[128];
	size_t length = protocol_ping(message, sizeof message, client->next_id++);
	return length && queue_message(client, message, length);
}

static void schedule_retry(HaClient *client) {
	client->socket = NULL;
	client->connection = HA_RETRYING;
	client->outgoing_count = 0;
	client->receive_length = 0;
	client->waiting_pong = false;
	client->established = false;
	client->close_requested = false;
	client->next_retry_ms = monotonic_ms() + (uint64_t)client->config->reconnect_seconds * 1000;
	set_status(client, "Reconnecting");
}

static bool process_message(HaClient *client, const char *message) {
	char notice[sizeof client->status];
	ProtocolEvent event = protocol_decode(message, client->config,
	                                      client->states_result_id,
	                                      client->subscription_result_id,
	                                      notice, sizeof notice);
	client->last_activity_ms = monotonic_ms();
	switch (event) {
	case PROTOCOL_AUTH_REQUIRED:
		client->connection = HA_AUTHENTICATING;
		set_status(client, "Authenticating");
		enqueue_auth(client);
		break;
	case PROTOCOL_AUTH_OK:
		client->connection = HA_READY;
		client->connected_at_ms = monotonic_ms();
		client->last_error[0] = '\0';
		set_status(client, "Connected");
		enqueue_subscription(client);
		break;
	case PROTOCOL_SUBSCRIPTION_OK:
		enqueue_initial_states(client);
		set_status(client, "Syncing");
		break;
	case PROTOCOL_AUTH_INVALID:
		set_error(client, "%s", notice);
		set_status(client, "Authentication failed");
		lws_close_reason(client->socket, LWS_CLOSE_STATUS_NORMAL,
		                 (unsigned char *)"authentication failed", 21);
		return false;
	case PROTOCOL_STATE_UPDATE:
		set_status(client, "Live");
		client->dirty = true;
		break;
	case PROTOCOL_COMMAND_OK:
		client->last_error[0] = '\0';
		client->dirty = true;
		break;
	case PROTOCOL_PONG:
		client->waiting_pong = false;
		client->dirty = true;
		break;
	case PROTOCOL_SERVER_ERROR:
		set_error(client, "Home Assistant: %s", notice);
		break;
	case PROTOCOL_NONE:
		break;
	}
	return true;
}

static int websocket_callback(struct lws *socket, enum lws_callback_reasons reason,
                              void *user, void *input, size_t length) {
	(void)user;
	HaClient *client = lws_context_user(lws_get_context(socket));
	if (!client)
		return 0;
	switch (reason) {
	case LWS_CALLBACK_CLIENT_CONNECTION_ERROR:
		{
			char reason[256];
			const char *text = input && length ? (const char *)input : "network unavailable";
			size_t available = input && length ? length : strlen(text);
			snprintf(reason, sizeof reason, "%.*s",
			         (int)(available < sizeof reason - 1 ? available : sizeof reason - 1),
			         text);
			set_error(client, "Connection failed: %s", reason);
		}
		schedule_retry(client);
		break;
	case LWS_CALLBACK_CLIENT_ESTABLISHED:
		client->socket = socket;
		client->established = true;
		client->established_at_ms = monotonic_ms();
		client->connection = HA_AUTHENTICATING;
		client->last_activity_ms = client->established_at_ms;
		set_status(client, "Waiting for authentication");
		fprintf(stderr, "WebSocket established; waiting for Home Assistant auth_required\n");
		fflush(stderr);
		lws_callback_on_writable(socket);
		break;
	case LWS_CALLBACK_CLIENT_RECEIVE:
		if (lws_is_first_fragment(socket)) {
			client->receive_length = 0;
		}
		if (length >= sizeof client->receive - client->receive_length) {
			set_error(client, "Home Assistant reply is too large: %s", "connection reset");
			return -1;
		}
		memcpy(client->receive + client->receive_length, input, length);
		client->receive_length += length;
		client->receive[client->receive_length] = '\0';
		if (lws_is_final_fragment(socket)) {
			bool keep_open = process_message(client, client->receive);
			client->receive_length = 0;
			if (!keep_open)
				return -1;
		}
		break;
	case LWS_CALLBACK_CLIENT_WRITEABLE: {
		if (client->close_requested)
			return -1;
		if (!client->outgoing_count)
			break;
		HaOutgoing *outgoing = &client->outgoing[0];
		unsigned char buffer[LWS_PRE + HA_MESSAGE_CAPACITY];
		memcpy(buffer + LWS_PRE, outgoing->message, outgoing->length);
		int written = lws_write(socket, buffer + LWS_PRE, outgoing->length, LWS_WRITE_TEXT);
		if (written < 0 || (size_t)written != outgoing->length)
			return -1;
		if (--client->outgoing_count)
			memmove(&client->outgoing[0], &client->outgoing[1],
			        client->outgoing_count * sizeof client->outgoing[0]);
		if (client->outgoing_count)
			lws_callback_on_writable(socket);
		break;
	}
	case LWS_CALLBACK_CLIENT_CLOSED:
		set_error(client, "Home Assistant disconnected: %s", "retrying");
		schedule_retry(client);
		break;
	default:
		break;
	}
	return 0;
}

static const struct lws_protocols protocols[] = {
	{ "ha-dashboard", websocket_callback, 0, 4096, 0, NULL, 0 },
	LWS_PROTOCOL_LIST_TERM
};

static bool connect_now(HaClient *client) {
	if (!read_token(client))
		return false;
	struct lws_client_connect_info connect = { 0 };
	connect.context = client->context;
	connect.address = client->host;
	connect.port = client->port;
	connect.path = client->path;
	connect.host = client->host;
	connect.origin = NULL;
	connect.protocol = NULL;
	connect.ssl_connection = client->secure ? LCCSCF_USE_SSL : 0;
	client->socket = lws_client_connect_via_info(&connect);
	if (!client->socket) {
		set_error(client, "Cannot start Home Assistant connection: %s", "libwebsockets rejected it");
		return false;
	}
	client->connection = HA_CONNECTING;
	client->connection_started_ms = monotonic_ms();
	client->last_activity_ms = client->connection_started_ms;
	set_status(client, "Connecting");
	return true;
}

bool ha_init(HaClient *client, DashboardConfig *config, char *error, size_t error_size) {
	if (!client || !config)
		return false;
	memset(client, 0, sizeof *client);
	client->config = config;
	client->connection = HA_DISCONNECTED;
	client->next_id = 1;
	if (!parse_websocket_url(client, error, error_size))
		return false;
	struct lws_context_creation_info info = { 0 };
	info.port = CONTEXT_PORT_NO_LISTEN;
	info.protocols = protocols;
	info.user = client;
	info.gid = -1;
	info.uid = -1;
	info.options = LWS_SERVER_OPTION_DO_SSL_GLOBAL_INIT;
	client->context = lws_create_context(&info);
	if (!client->context) {
		snprintf(error, error_size, "cannot create WebSocket context");
		return false;
	}
	set_status(client, "Connecting");
	return true;
}

void ha_destroy(HaClient *client) {
	if (client && client->context) {
		lws_context_destroy(client->context);
		client->context = NULL;
		client->socket = NULL;
	}
	memset(client->token, 0, sizeof client->token);
}

void ha_service(HaClient *client) {
	if (!client || !client->context)
		return;
	uint64_t now = monotonic_ms();
	if (!client->socket && now >= client->next_retry_ms) {
		if (!connect_now(client)) {
			client->next_retry_ms = now +
				(uint64_t)client->config->reconnect_seconds * 1000;
		} else {
			now = monotonic_ms();
		}
	}
	if (client->socket && !client->close_requested) {
		bool expired_connect = !client->established &&
		                       now - client->connection_started_ms > 60000;
		bool expired_auth = client->established && !ha_is_ready(client) &&
		                    now - client->established_at_ms > 30000;
		bool expired_pong = client->waiting_pong &&
		                    now - client->ping_sent_ms > 10000;
		if (expired_connect || expired_auth || expired_pong) {
			const char *stage = expired_connect ? "TCP/WebSocket handshake" :
			                    expired_auth ? "Home Assistant authentication" : "heartbeat";
			set_error(client, "%s timed out: %s", stage, "reconnecting");
			client->close_requested = true;
			lws_callback_on_writable(client->socket);
		} else if (ha_is_ready(client) && !client->waiting_pong &&
		           now - client->last_activity_ms > 30000) {
			if (enqueue_ping(client)) {
				client->waiting_pong = true;
				client->ping_sent_ms = now;
			}
		}
	}
	lws_service(client->context, 40);
}

bool ha_is_ready(const HaClient *client) {
	return client && client->connection == HA_READY;
}

bool ha_consume_dirty(HaClient *client) {
	bool dirty = client->dirty;
	client->dirty = false;
	return dirty;
}

const char *ha_status(const HaClient *client) {
	static char status[320];
	if (!client)
		return "Not initialized";
	if (client->last_error[0]) {
		snprintf(status, sizeof status, "%.63s - %.253s",
		         client->status, client->last_error);
		return status;
	}
	return client->status;
}

bool ha_has_error(const HaClient *client) {
	return client && client->last_error[0];
}

static bool call_service(HaClient *client, const char *domain, const char *service,
                          const char *entity, const char *numeric_field, double value) {
	if (!ha_is_ready(client)) {
		set_error(client, "Cannot control entity: %s", "not connected to Home Assistant");
		return false;
	}
	char message[1024];
	size_t length = protocol_call_service(message, sizeof message, client->next_id++, domain,
	                                     service, entity, numeric_field, value);
	return length < sizeof message && queue_message(client, message, length);
}

bool ha_light_toggle(HaClient *client, const DashboardCard *card) {
	return card && call_service(client, "light", "toggle", card->entity, NULL, 0);
}

bool ha_light_set(HaClient *client, const DashboardCard *card, bool on) {
	return card && call_service(client, "light", on ? "turn_on" : "turn_off",
	                            card->entity, NULL, 0);
}

bool ha_light_brightness(HaClient *client, const DashboardCard *card, double brightness) {
	if (brightness < 0)
		brightness = 0;
	if (brightness > 255)
		brightness = 255;
	return card && call_service(client, "light", "turn_on", card->entity,
	                            "brightness", brightness);
}

bool ha_media_toggle(HaClient *client, const DashboardCard *card) {
	return card && call_service(client, "media_player", "media_play_pause", card->entity, NULL, 0);
}

bool ha_media_volume(HaClient *client, const DashboardCard *card, double volume) {
	if (volume < 0)
		volume = 0;
	if (volume > 1)
		volume = 1;
	if (card && card->volume_entity[0]) {
		double value = card->volume_minimum +
			(card->volume_maximum - card->volume_minimum) * volume;
		return call_service(client, "number", "set_value", card->volume_entity,
		                    "value", value);
	}
	return card && call_service(client, "media_player", "volume_set", card->entity,
	                            "volume_level", volume);
}

bool ha_number_value(HaClient *client, const DashboardCard *card, double value) {
	return card && call_service(client, "number", "set_value", card->entity, "value", value);
}

bool ha_switch_toggle(HaClient *client, const DashboardCard *card) {
	return card && call_service(client, "switch", "toggle", card->entity, NULL, 0);
}

bool ha_select_option(HaClient *client, const DashboardCard *card, const char *option) {
	if (!ha_is_ready(client) || !card || !option) {
		set_error(client, "Cannot select option: %s", "not connected or option is invalid");
		return false;
	}
	char message[1024];
	size_t length = protocol_call_service_string(message, sizeof message, client->next_id++,
		"select", "select_option", card->entity, "option", option);
	return length < sizeof message && queue_message(client, message, length);
}
