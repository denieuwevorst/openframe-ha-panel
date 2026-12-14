#ifndef OFHA_HA_H
#define OFHA_HA_H

#include "config.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct lws_context;
struct lws;

#define HA_OUTGOING_CAPACITY 16
#define HA_MESSAGE_CAPACITY 4096
#define HA_RECEIVE_CAPACITY (1024 * 1024)

typedef struct {
	char message[HA_MESSAGE_CAPACITY];
	size_t length;
} HaOutgoing;

typedef enum {
	HA_DISCONNECTED,
	HA_CONNECTING,
	HA_AUTHENTICATING,
	HA_READY,
	HA_RETRYING
} HaConnectionState;

typedef struct HaClient {
	DashboardConfig *config;
	struct lws_context *context;
	struct lws *socket;
	HaConnectionState connection;
	char host[300];
	char path[512];
	int port;
	bool secure;
	uint64_t next_retry_ms;
	uint64_t connected_at_ms;
	int next_id;
	int states_result_id;
	int subscription_result_id;
	char token[2048];
	char receive[HA_RECEIVE_CAPACITY];
	size_t receive_length;
	HaOutgoing outgoing[HA_OUTGOING_CAPACITY];
	size_t outgoing_count;
	char status[256];
	char last_error[256];
	uint64_t last_activity_ms;
	uint64_t ping_sent_ms;
	uint64_t connection_started_ms;
	uint64_t established_at_ms;
	bool waiting_pong;
	bool established;
	bool close_requested;
	bool dirty;
} HaClient;

bool ha_init(HaClient *client, DashboardConfig *config, char *error, size_t error_size);
void ha_destroy(HaClient *client);
void ha_service(HaClient *client);
bool ha_is_ready(const HaClient *client);
bool ha_consume_dirty(HaClient *client);
bool ha_has_error(const HaClient *client);
const char *ha_status(const HaClient *client);
bool ha_light_toggle(HaClient *client, const DashboardCard *card);
bool ha_light_set(HaClient *client, const DashboardCard *card, bool on);
bool ha_light_brightness(HaClient *client, const DashboardCard *card, double brightness);
bool ha_media_toggle(HaClient *client, const DashboardCard *card);
bool ha_media_volume(HaClient *client, const DashboardCard *card, double volume);
bool ha_number_value(HaClient *client, const DashboardCard *card, double value);
bool ha_switch_toggle(HaClient *client, const DashboardCard *card);
bool ha_select_option(HaClient *client, const DashboardCard *card, const char *option);

#endif
