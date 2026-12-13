#ifndef OFHA_JSON_H
#define OFHA_JSON_H

#include <stddef.h>
#include <stdbool.h>

typedef enum {
	JSON_NULL,
	JSON_BOOLEAN,
	JSON_NUMBER,
	JSON_STRING,
	JSON_ARRAY,
	JSON_OBJECT
} JsonType;

typedef struct Json Json;

struct Json {
	JsonType type;
	union {
		bool boolean;
		double number;
		char *string;
		struct {
			Json **items;
			size_t count;
		} array;
		struct {
			char **keys;
			Json **items;
			size_t count;
		} object;
	} as;
};

Json *json_parse(const char *text, char *error, size_t error_size);
void json_free(Json *value);
const Json *json_object_get(const Json *object, const char *key);
const char *json_string(const Json *value);
double json_number(const Json *value, double fallback);
bool json_boolean(const Json *value, bool fallback);
size_t json_append_escaped(char *output, size_t output_size, const char *input);

#endif
