#include <stdio.h>
#include <string.h>
#include <time.h>

/*
 *TODO:
 * - send message to discord
 * - process games list
 * - don't forget "Tsudei is furaidei in California!"
 */


typedef struct {
	char is_match;
	int diff_years;
} date_result;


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


void send_post_to_discord (char * post_text) {

	printf("%s\n", post_text);
}


void games_list_handler (char * games_file_location) {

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
