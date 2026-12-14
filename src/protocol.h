#ifndef OFHA_PROTOCOL_H
#define OFHA_PROTOCOL_H

#include "config.h"
#include "json.h"

#include <stddef.h>

typedef enum {
	PROTOCOL_NONE,
	PROTOCOL_AUTH_REQUIRED,
	PROTOCOL_AUTH_OK,
	PROTOCOL_AUTH_INVALID,
	PROTOCOL_STATE_UPDATE,
	PROTOCOL_SUBSCRIPTION_OK,
	PROTOCOL_COMMAND_OK,
	PROTOCOL_PONG,
	PROTOCOL_SERVER_ERROR
} ProtocolEvent;

ProtocolEvent protocol_decode(const char *message, DashboardConfig *config,
                              int states_result_id, int subscription_result_id,
                              char *notice, size_t notice_size);
size_t protocol_auth(char *output, size_t size, const char *token);
size_t protocol_get_states(char *output, size_t size, int id);
size_t protocol_subscribe_states(char *output, size_t size, int id);
size_t protocol_ping(char *output, size_t size, int id);
size_t protocol_call_service(char *output, size_t size, int id, const char *domain,
                             const char *service, const char *entity,
                             const char *numeric_field, double numeric_value);
size_t protocol_call_service_string(char *output, size_t size, int id,
                                    const char *domain, const char *service,
                                    const char *entity, const char *field,
                                    const char *value);

#endif
