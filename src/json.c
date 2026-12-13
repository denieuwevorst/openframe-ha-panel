#define _POSIX_C_SOURCE 200809L
#include "json.h"

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
	const char *text;
	size_t pos;
	char *error;
	size_t error_size;
	unsigned depth;
} Parser;

static void fail(Parser *parser, const char *message) {
	if (!parser->error || parser->error_size == 0 || parser->error[0])
		return;
	snprintf(parser->error, parser->error_size, "%s at byte %zu", message, parser->pos);
}

static void skip_space(Parser *parser) {
	while (isspace((unsigned char)parser->text[parser->pos]))
		parser->pos++;
}

static int hex_digit(char c) {
	if (c >= '0' && c <= '9')
		return c - '0';
	if (c >= 'a' && c <= 'f')
		return c - 'a' + 10;
	if (c >= 'A' && c <= 'F')
		return c - 'A' + 10;
	return -1;
}

static int append_utf8(char *out, size_t *used, unsigned codepoint) {
	if (codepoint <= 0x7f) {
		out[(*used)++] = (char)codepoint;
	} else if (codepoint <= 0x7ff) {
		out[(*used)++] = (char)(0xc0 | (codepoint >> 6));
		out[(*used)++] = (char)(0x80 | (codepoint & 0x3f));
	} else {
		if (codepoint >= 0xd800 && codepoint <= 0xdfff)
			return -1;
		out[(*used)++] = (char)(0xe0 | (codepoint >> 12));
		out[(*used)++] = (char)(0x80 | ((codepoint >> 6) & 0x3f));
		out[(*used)++] = (char)(0x80 | (codepoint & 0x3f));
	}
	return 0;
}

static char *parse_string(Parser *parser) {
	if (parser->text[parser->pos] != '"') {
		fail(parser, "expected string");
		return NULL;
	}
	parser->pos++;
	const size_t remaining = strlen(parser->text + parser->pos);
	char *out = malloc(remaining + 1);
	if (!out) {
		fail(parser, "out of memory");
		return NULL;
	}
	size_t used = 0;
	while (parser->text[parser->pos]) {
		unsigned char c = (unsigned char)parser->text[parser->pos++];
		if (c == '"') {
			out[used] = '\0';
			return out;
		}
		if (c < 0x20) {
			free(out);
			fail(parser, "control character in string");
			return NULL;
		}
		if (c != '\\') {
			out[used++] = (char)c;
			continue;
		}
		c = (unsigned char)parser->text[parser->pos++];
		switch (c) {
		case '"': out[used++] = '"'; break;
		case '\\': out[used++] = '\\'; break;
		case '/': out[used++] = '/'; break;
		case 'b': out[used++] = '\b'; break;
		case 'f': out[used++] = '\f'; break;
		case 'n': out[used++] = '\n'; break;
		case 'r': out[used++] = '\r'; break;
		case 't': out[used++] = '\t'; break;
		case 'u': {
			unsigned value = 0;
			for (int i = 0; i < 4; i++) {
				int digit = hex_digit(parser->text[parser->pos++]);
				if (digit < 0) {
					free(out);
					fail(parser, "invalid unicode escape");
					return NULL;
				}
				value = (value << 4) | (unsigned)digit;
			}
			if (value >= 0xd800 && value <= 0xdbff &&
			    parser->text[parser->pos] == '\\' && parser->text[parser->pos + 1] == 'u') {
				parser->pos += 2;
				unsigned low = 0;
				for (int i = 0; i < 4; i++) {
					int digit = hex_digit(parser->text[parser->pos++]);
					if (digit < 0) {
						free(out);
						fail(parser, "invalid surrogate escape");
						return NULL;
					}
					low = (low << 4) | (unsigned)digit;
				}
				if (low < 0xdc00 || low > 0xdfff) {
					free(out);
					fail(parser, "invalid low surrogate");
					return NULL;
				}
				value = 0x10000 + ((value - 0xd800) << 10) + (low - 0xdc00);
				char encoded[4];
				encoded[0] = (char)(0xf0 | (value >> 18));
				encoded[1] = (char)(0x80 | ((value >> 12) & 0x3f));
				encoded[2] = (char)(0x80 | ((value >> 6) & 0x3f));
				encoded[3] = (char)(0x80 | (value & 0x3f));
				memcpy(out + used, encoded, sizeof encoded);
				used += sizeof encoded;
			} else if (append_utf8(out, &used, value) < 0) {
				free(out);
				fail(parser, "invalid surrogate");
				return NULL;
			}
			break;
		}
		default:
			free(out);
			fail(parser, "invalid string escape");
			return NULL;
		}
	}
	free(out);
	fail(parser, "unterminated string");
	return NULL;
}

static Json *new_value(JsonType type) {
	Json *value = calloc(1, sizeof *value);
	if (value)
		value->type = type;
	return value;
}

static Json *parse_value(Parser *parser);

static Json *parse_array(Parser *parser) {
	parser->pos++;
	Json *array = new_value(JSON_ARRAY);
	if (!array) {
		fail(parser, "out of memory");
		return NULL;
	}
	skip_space(parser);
	if (parser->text[parser->pos] == ']') {
		parser->pos++;
		return array;
	}
	for (;;) {
		skip_space(parser);
		Json *item = parse_value(parser);
		if (!item) {
			json_free(array);
			return NULL;
		}
		Json **items = realloc(array->as.array.items,
		                       (array->as.array.count + 1) * sizeof *items);
		if (!items) {
			json_free(item);
			json_free(array);
			fail(parser, "out of memory");
			return NULL;
		}
		array->as.array.items = items;
		array->as.array.items[array->as.array.count++] = item;
		skip_space(parser);
		char next = parser->text[parser->pos++];
		if (next == ']')
			return array;
		if (next != ',') {
			json_free(array);
			fail(parser, "expected comma or closing bracket");
			return NULL;
		}
	}
}

static Json *parse_object(Parser *parser) {
	parser->pos++;
	Json *object = new_value(JSON_OBJECT);
	if (!object) {
		fail(parser, "out of memory");
		return NULL;
	}
	skip_space(parser);
	if (parser->text[parser->pos] == '}') {
		parser->pos++;
		return object;
	}
	for (;;) {
		skip_space(parser);
		char *key = parse_string(parser);
		if (!key) {
			json_free(object);
			return NULL;
		}
		skip_space(parser);
		if (parser->text[parser->pos++] != ':') {
			free(key);
			json_free(object);
			fail(parser, "expected colon");
			return NULL;
		}
		skip_space(parser);
		Json *item = parse_value(parser);
		if (!item) {
			free(key);
			json_free(object);
			return NULL;
		}
		size_t next_count = object->as.object.count + 1;
		char **keys = realloc(object->as.object.keys, next_count * sizeof *keys);
		if (!keys) {
			free(key);
			json_free(item);
			json_free(object);
			fail(parser, "out of memory");
			return NULL;
		}
		object->as.object.keys = keys;
		Json **items = realloc(object->as.object.items, next_count * sizeof *items);
		if (!items) {
			free(key);
			json_free(item);
			json_free(object);
			fail(parser, "out of memory");
			return NULL;
		}
		object->as.object.items = items;
		object->as.object.keys[object->as.object.count] = key;
		object->as.object.items[object->as.object.count] = item;
		object->as.object.count++;
		skip_space(parser);
		char next = parser->text[parser->pos++];
		if (next == '}')
			return object;
		if (next != ',') {
			json_free(object);
			fail(parser, "expected comma or closing brace");
			return NULL;
		}
	}
}

static Json *parse_value_inner(Parser *parser) {
	skip_space(parser);
	char c = parser->text[parser->pos];
	if (c == '{')
		return parse_object(parser);
	if (c == '[')
		return parse_array(parser);
	if (c == '"') {
		Json *value = new_value(JSON_STRING);
		if (!value) {
			fail(parser, "out of memory");
			return NULL;
		}
		value->as.string = parse_string(parser);
		if (!value->as.string) {
			free(value);
			return NULL;
		}
		return value;
	}
	if (!strncmp(parser->text + parser->pos, "true", 4)) {
		parser->pos += 4;
		Json *value = new_value(JSON_BOOLEAN);
		if (value)
			value->as.boolean = true;
		return value;
	}
	if (!strncmp(parser->text + parser->pos, "false", 5)) {
		parser->pos += 5;
		Json *value = new_value(JSON_BOOLEAN);
		if (value)
			value->as.boolean = false;
		return value;
	}
	if (!strncmp(parser->text + parser->pos, "null", 4)) {
		parser->pos += 4;
		return new_value(JSON_NULL);
	}
	if (c == '-' || isdigit((unsigned char)c)) {
		char *end;
		errno = 0;
		double number = strtod(parser->text + parser->pos, &end);
		if (end == parser->text + parser->pos || errno == ERANGE) {
			fail(parser, "invalid number");
			return NULL;
		}
		parser->pos += (size_t)(end - (parser->text + parser->pos));
		Json *value = new_value(JSON_NUMBER);
		if (value)
			value->as.number = number;
		return value;
	}
	fail(parser, "unexpected token");
	return NULL;
}

static Json *parse_value(Parser *parser) {
	if (parser->depth >= 64) {
		fail(parser, "JSON nesting is too deep");
		return NULL;
	}
	parser->depth++;
	Json *value = parse_value_inner(parser);
	parser->depth--;
	return value;
}

Json *json_parse(const char *text, char *error, size_t error_size) {
	if (!text) {
		if (error && error_size)
			snprintf(error, error_size, "JSON input is null");
		return NULL;
	}
	if (error && error_size)
		error[0] = '\0';
	Parser parser = { text, 0, error, error_size, 0 };
	Json *value = parse_value(&parser);
	if (!value)
		return NULL;
	skip_space(&parser);
	if (text[parser.pos] != '\0') {
		json_free(value);
		fail(&parser, "trailing data");
		return NULL;
	}
	return value;
}

void json_free(Json *value) {
	if (!value)
		return;
	if (value->type == JSON_STRING) {
		free(value->as.string);
	} else if (value->type == JSON_ARRAY) {
		for (size_t i = 0; i < value->as.array.count; i++)
			json_free(value->as.array.items[i]);
		free(value->as.array.items);
	} else if (value->type == JSON_OBJECT) {
		for (size_t i = 0; i < value->as.object.count; i++) {
			free(value->as.object.keys[i]);
			json_free(value->as.object.items[i]);
		}
		free(value->as.object.keys);
		free(value->as.object.items);
	}
	free(value);
}

const Json *json_object_get(const Json *object, const char *key) {
	if (!object || object->type != JSON_OBJECT)
		return NULL;
	for (size_t i = 0; i < object->as.object.count; i++)
		if (!strcmp(object->as.object.keys[i], key))
			return object->as.object.items[i];
	return NULL;
}

const char *json_string(const Json *value) {
	return value && value->type == JSON_STRING ? value->as.string : NULL;
}

double json_number(const Json *value, double fallback) {
	return value && value->type == JSON_NUMBER ? value->as.number : fallback;
}

bool json_boolean(const Json *value, bool fallback) {
	return value && value->type == JSON_BOOLEAN ? value->as.boolean : fallback;
}

size_t json_append_escaped(char *output, size_t output_size, const char *input) {
	size_t used = 0;
	for (const unsigned char *p = (const unsigned char *)(input ? input : ""); *p; p++) {
		const char *escape = NULL;
		switch (*p) {
		case '"': escape = "\\\""; break;
		case '\\': escape = "\\\\"; break;
		case '\b': escape = "\\b"; break;
		case '\f': escape = "\\f"; break;
		case '\n': escape = "\\n"; break;
		case '\r': escape = "\\r"; break;
		case '\t': escape = "\\t"; break;
		}
		if (escape) {
			while (*escape) {
				if (output && output_size && used + 1 < output_size)
					output[used] = *escape;
				used++;
				escape++;
			}
		} else if (*p < 0x20) {
			char sequence[7];
			int length = snprintf(sequence, sizeof sequence, "\\u%04x", *p);
			for (int i = 0; i < length; i++) {
				if (output && output_size && used + 1 < output_size)
					output[used] = sequence[i];
				used++;
			}
		} else {
			if (output && output_size && used + 1 < output_size)
				output[used] = (char)*p;
			used++;
		}
	}
	if (output && output_size)
		output[used < output_size ? used : output_size - 1] = '\0';
	return used;
}
