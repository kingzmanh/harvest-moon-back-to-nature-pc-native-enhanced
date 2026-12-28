/* report.c: online_report.txt beside the game: how the connection to the other player was. Numbers and plain words only: never an address, a code or a name */
#pragma once
void report_begin(const char *how); void report(const char *line); void report_tick(int mode, const char *way, double held); void report_end(void);
