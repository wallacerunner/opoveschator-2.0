#include <stdio.h>
#include <stdint.h>
#include <unistd.h>
#include <stdlib.h>
#include <string.h>
#define __USE_XOPEN
#include <time.h>
#include <curl/curl.h>
#include <curl/easy.h>
#include <libxml/parser.h>
#include <libxml/tree.h>
#include <libxml/xmlstring.h>
#include <libxml/xpath.h>
#include ".secret.h"
// #define DISCORD_HOOK "http://localhost:8080/"


#define UPDATE_PERIOD 7
#define STEAM_FEED_URL "https://store.steampowered.com/feeds/newshub/app/%s/"


typedef struct {
	char is_match;
	int diff_years;
} date_result;

struct string {
	char *ptr;
	size_t len;
};

struct last_game_update {
	char date[32];
	char title[500];
};

date_result check_date (char * date, date_result * result) {
	int year = 0;
	char month, day = 0;
	const short ASCII_TO_NUM = 48;

	time_t t = time(NULL);
	struct tm now = *localtime(&t);

	year = (date[0] - ASCII_TO_NUM) * 1000
		+ (date[1] - ASCII_TO_NUM) * 100
		+ (date[2] - ASCII_TO_NUM) * 10
		+ (date[3] - ASCII_TO_NUM);

	month = (date[5] - ASCII_TO_NUM) * 10
		+ (date[6] - ASCII_TO_NUM);

	day = (date[8] - ASCII_TO_NUM) * 10
		+ (date[9] - ASCII_TO_NUM);

	if(month == (now.tm_mon + 1
		&& day == now.tm_mday
	)) {
		result->is_match = 1;
		result->diff_years = now.tm_year + 1900 - year;
	}

	return *result;
}


void escape_string (char *string, char *result) {
	int i = 0;
	uint8_t byte = 0;
	while ((byte = (uint8_t) string[i++])) {
		char buf[7];
		if ((byte < 0x20) || (byte >= 127)) {
			sprintf(buf, "\\u%04x", byte);
		} else {
			if ((byte == '\\') || (byte == '"')) {
				sprintf(buf, "\\%c", byte);
			} else {
				sprintf(buf, "%c", byte);
			}
		}
		strcat(result, buf);
	}
	strcat(result, "\0");
}


void send_post_to_discord (char * post_text) {

	char json[21000] = {0};
	char escaped_text[20000] = {0};
	escape_string(post_text, escaped_text);
	snprintf(json, sizeof(json), "{\"username\": \"Opoveschator\", \"content\": \"%s\"}", escaped_text);

	CURL * curl;
	CURLcode curl_result;
	curl = curl_easy_init();
	if (curl) {
		struct curl_slist *headers = NULL;
		headers = curl_slist_append(headers, "Accept: application/json");
		headers = curl_slist_append(headers, "Content-Type: application/json");
		headers = curl_slist_append(headers, "charset: utf-8");
		curl_easy_setopt(curl, CURLOPT_URL, DISCORD_HOOK);
		curl_easy_setopt(curl, CURLOPT_POSTFIELDS, json);
		curl_easy_setopt(curl, CURLOPT_CUSTOMREQUEST, "POST");
		curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);

		curl_result = curl_easy_perform(curl);
		if(curl_result != CURLE_OK) {
			fprintf(stderr, "curl_easy_perform() failed: %s\n",
					curl_easy_strerror(curl_result));
		}

		curl_easy_cleanup(curl);
	}
	// printf("%s\n", post_text);
}




char * get_content_by_xpath (xmlDocPtr doc, xmlChar * xpath, char *result) {
	xmlXPathContextPtr xpath_ctx = xmlXPathNewContext(doc);
	if (xpath_ctx == NULL) {
		fprintf(stderr, "Failed to create XPath context\n");
		return "";
	}

	xmlXPathObjectPtr xpath_obj = xmlXPathEvalExpression(xpath, xpath_ctx);
	if (xpath_obj == NULL) {
		fprintf(stderr, "Failed to eval last_post_xpath\n");
		xmlXPathFreeContext(xpath_ctx);
		return "";
	}
	xmlNodePtr item = xpath_obj->nodesetval->nodeTab[0];
	// is content now saved in result, separately from item?
	// result = (char *) item->children->content;
	strcpy(result, (char *) item->children->content);
	// char result[200] = {0};
	// snprintf(result, 200, "%s", item->content);
	xmlXPathFreeObject(xpath_obj);
	xmlXPathFreeContext(xpath_ctx);
	return result;
}

/**
 * example3Func:
 * @content: the content of the document
 * @length: the length in bytes
 *
 * Parse the in memory document and free the resulting tree
 */
void
parse_xml (const char *content, int length, struct last_game_update *lgu) {
	xmlDocPtr doc; /* the resulting document tree */

	/*
	 * The document being in memory, it have no base per RFC 2396,
	 * and the "noname.xml" argument will serve as its base.
	 */
	doc = xmlReadMemory(content, length, "noname.xml", NULL, 0);
	if (doc == NULL) {
		fprintf(stderr, "Failed to parse document\n");
		return;
	}

	// process XML...
	char result[1000] = {0};

	xmlChar * last_post_content_xpath = BAD_CAST "//item[1]/title";
	get_content_by_xpath(doc, last_post_content_xpath, result);
	if (snprintf(lgu->title, sizeof(lgu->title), "%s", result) >= sizeof(lgu->title)) {
		// oh no, string got truncated
	}

	xmlChar * last_post_date_xpath = BAD_CAST "//item[1]/pubDate";
	get_content_by_xpath(doc, last_post_date_xpath, result);
	if (snprintf(lgu->date, sizeof(lgu->date), "%s", result) >= sizeof(lgu->date)) {
		// oh no, string got truncated
	}

	xmlFreeDoc(doc);
}




size_t writefunc(void *ptr, size_t size, size_t nmemb, struct string *s)
{
	size_t new_len = s->len + size*nmemb;
	s->ptr = realloc(s->ptr, new_len+1);
	if (s->ptr == NULL) {
		fprintf(stderr, "realloc() failed\n");
		exit(EXIT_FAILURE);
	}
	memcpy(s->ptr+s->len, ptr, size*nmemb);
	s->ptr[new_len] = '\0';
	s->len = new_len;

	return size*nmemb;
}


void query_steam (char * game_id, struct last_game_update *lgu) {

	char url[500] = {0};
	sprintf(url, STEAM_FEED_URL, game_id);

	CURL * curl;
	CURLcode curl_result;
	curl = curl_easy_init();
	if (curl) {
		struct string s;
		s.len = 0;
		s.ptr = malloc(1);
		if (s.ptr == NULL) {
			perror("malloc() failed");
			exit(EXIT_FAILURE);
		}
		s.ptr[0] = '\0';

		curl_easy_setopt(curl, CURLOPT_URL, url);
		curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, writefunc);
		curl_easy_setopt(curl, CURLOPT_WRITEDATA, &s);
		curl_result = curl_easy_perform(curl);
		if(curl_result != CURLE_OK) {
			fprintf(stderr, "curl_easy_perform() failed: %s\n",
					curl_easy_strerror(curl_result));
		}
		else {
			parse_xml(s.ptr, s.len, lgu);
		}

		free(s.ptr);
		curl_easy_cleanup(curl);
	}
}


void games_list_handler (char * games_file_location) {

	FILE * dates_file = fopen(games_file_location, "r");
	if (dates_file == NULL) {
		fprintf(stderr, "Can't open file %s\n", games_file_location);
		return;
	}

	char notification_required = 0;
	char notif_accum[900] = {0};
	int bytes_read = 0;
	char * line = NULL;
	size_t len = 0;
	char game_id[10];
	char game_name[256];
	time_t t = time(NULL);
	struct tm now = *localtime(&t);
	while ((bytes_read = getline(&line, &len, dates_file)) != -1) {
		if (line[0] == '\n' || line[0] == '\0') continue;

		// printf("bytes: %i, length: %lu line:\n", bytes_read, len);
		// fwrite(line, bytes_read, 1, stdout);

		int i = 0;
		while (line[i] != ',') {
			game_id[i] = line[i];
			i ++;
		}
		game_id[i] = '\0';
		i ++;

		int j = 0;
		while (i < bytes_read) {
			game_name[j] = line[i];
			i ++;
			j ++;
		}
		game_name[j - 1] = '\0';

		// get last news from steam
		struct last_game_update lgu;
		query_steam(game_id, &lgu);
		// printf("%s: [%s] %s", game_name, lgu.date, lgu.title);

		struct tm parsed_date;
		// Fri, 26 Dec 2025 18:50:37 +0000
		strptime(lgu.date, "%a, %d %b %Y %T %z", &parsed_date);
		if ((now.tm_year * 365 + now.tm_yday) - (parsed_date.tm_year * 365 + parsed_date.tm_yday) < UPDATE_PERIOD) {
			notification_required = 1;
			char tmp_str[1000] = {0};
			snprintf(tmp_str, sizeof(tmp_str), "\n%s -- %s", game_name, lgu.title);
			strcat(notif_accum, tmp_str);
		}
	}

	char notification_text[10000] = {0}; // "Rejoice! Today:";
	int wait = (rand() / 1000) * 12 / (RAND_MAX / 1000) + 3;
	if (notification_required > 0) {
		sprintf(notification_text, "The following games were updated in last %d days: ", UPDATE_PERIOD);
		strcat(notification_text, notif_accum);

	} else {
		sprintf(notification_text, "No games were updated in last %d days.", UPDATE_PERIOD);
	}

	strcat(notification_text, "\0");
	send_post_to_discord(notification_text);
	sleep(wait);
	send_post_to_discord("Also, today is Friday in California.");

}


void dates_list_handler (char * dates_file_location) {
	FILE * dates_file = fopen(dates_file_location, "r");
	if (dates_file == NULL) {
		fprintf(stderr, "Can't open file %s\n", dates_file_location);
		return;
	}

	char notification_text[10000] = {0}; // "Rejoice! Today:";
	strcpy(notification_text, "Rejoice! Today:");
	char notification_required = 0;
	int bytes_read = 0;
	char * line = NULL;
	size_t len = 0;
	char record_date[11];
	char record_type[3];
	char record_text[200];
	while ((bytes_read = getline(&line, &len, dates_file)) != -1) {
		if (line[0] == '\n' || line[0] == '\0') continue;

		// printf("bytes: %i, length: %lu line:\n", bytes_read, len);
		// fwrite(line, bytes_read, 1, stdout);

		enum { DATE, TYPE, TEXT } field_num = 0;
		for (int i = 0; i < bytes_read; i ++) {
			if (line[i] == ' ') continue;
			if (line[i] == ',') {
				field_num ++;
				continue;
			}
			if (field_num == DATE && line[i] == '[') {
				int start = ++ i;
				while (line[i] != ']' && i < bytes_read) {
					record_date[i - start] = line[i];
					i ++;
				}
				record_date[i - start] = '\0';
				continue;
			}
			if (field_num == TYPE) {
				record_type[0] = line[i];
				record_type[1] = line[i + 1];
				record_type[2] = '\0';
				i ++;
				continue;
			}
			if (field_num == TEXT) {
				int start = i;
				while (i < bytes_read - 1) {
					record_text[i - start] = line[i];
					i ++;
				}
				record_text[i - start] = '\0';
			}
		}
		date_result dr;
		check_date(record_date, &dr);
		if (dr.is_match == 1) {
			notification_required ++;
			// save for later
			char tmp_str[300] = {0};
			if (strcmp(record_type, "bd") == 0) {
				snprintf(tmp_str, 300, "\n%s celebrates birthday and turns %d!", record_text, dr.diff_years);

			} else { // dt is default

				if (dr.diff_years > 0) { // happened in past
					snprintf(tmp_str, 300, "\n%s happened exactly %d years ago!", record_text, dr.diff_years);
				} else {
					snprintf(tmp_str, 300, "\n%s!", record_text);
				}
			}

			strcat(notification_text, tmp_str);
		}
	}


	// send accumulated notification
	if (notification_required) {
		strcat(notification_text, "\0");
		send_post_to_discord(notification_text);
	}
}


int main (int argc, char * argv[]) {
	if (argc < 3) {
		fprintf(stderr, "Not enough arguments provided\n");
		return 1;
	}

	// choose mode: dates or games

	if (strcmp(argv[1], "games") == 0) {
		// run steam feeds checker
		games_list_handler(argv[2]);

	} else if (strcmp(argv[1], "dates") == 0) {
		// run dates parser
		dates_list_handler(argv[2]);

	} else {
		fprintf(stderr, "Wrong mode specified\n");
		return 1;
	}
}
